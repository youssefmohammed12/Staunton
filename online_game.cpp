// Staunton online - game integration manager. See online_game.h.
#include "online_game.h"
#include "online_proto.h"
#include "online_net.h"
#include "online_crypto.h"
#include "online_engine.h"
#include "Staunton.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

const char* const kOnlineTcNames[] = {"No clock", "10+0", "15+10", "30+0"};
static_assert((int)(sizeof(kOnlineTcNames) / sizeof(kOnlineTcNames[0])) == ONLINE_TC_COUNT,
              "kOnlineTcNames must hold exactly ONLINE_TC_COUNT entries");
// Online TC identity -> local TC identity (engine.cpp), with the
// one base-clock override the local table cannot express: 30+0
// reuses 10+0's row for its zero increment and overrides the
// base clocks after Restart. Every other choice derives its
// base from TC_LIST via this mapping (the old kOnlineBaseSec
// mirror is deleted - one less table to drift).
struct OnlineTcDef { TcId localTc; float baseOverrideSec; }; // baseOverrideSec 0 = derive from TC_LIST[localTc].base
static const OnlineTcDef kOnlineTcDefs[] = {
    {TC_NO_CLOCK, 0.0f}, {TC_10_0, 0.0f}, {TC_15_10, 0.0f}, {TC_10_0, 1800.0f}
};
static_assert((int)(sizeof(kOnlineTcDefs) / sizeof(kOnlineTcDefs[0])) == ONLINE_TC_COUNT,
              "kOnlineTcDefs must hold exactly ONLINE_TC_COUNT entries");

OnlineGameState gOnline;

// Batch 1B mutation firewall allowance (see online_game.h).
// Implementation-private: only this file's authoritative
// operations (setup, commits, SYNC reconstruction) may open it.
static int gInternalMutationDepth = 0;
struct OnlineInternalMutation {
    OnlineInternalMutation() { gInternalMutationDepth++; }
    ~OnlineInternalMutation() { gInternalMutationDepth--; }
    OnlineInternalMutation(const OnlineInternalMutation&) = delete;
    OnlineInternalMutation& operator=(const OnlineInternalMutation&) = delete;
};

// ------------------------------------------------------------------
#ifdef STAUNTON_ONLINE_TESTING
static int gTestRngSuccessesLeft = -1;  // seam: fail once after N successes
void OnlineTestFailGameRngAfter(int successes) {
    gTestRngSuccessesLeft = successes;
}
#endif
static bool GameRng(uint8_t* dst, size_t len) {
#ifdef STAUNTON_ONLINE_TESTING
    if (gTestRngSuccessesLeft == 0) {
        gTestRngSuccessesLeft = -1;
        return false;
    }
    if (gTestRngSuccessesLeft > 0) gTestRngSuccessesLeft--;
#endif
#ifdef _WIN32
    return BCRYPT_SUCCESS(BCryptGenRandom(nullptr, dst, ULONG(len),
                                          BCRYPT_USE_SYSTEM_PREFERRED_RNG));
#else
    FILE* f = fopen("/dev/urandom", "rb");
    if (!f) return false;
    bool ok = fread(dst, 1, len, f) == len;
    fclose(f);
    return ok;
#endif
}

// ------------------------------------------------------------------
// Connect code: "IP:PORT#BASE64URL" (secret is 32 bytes -> 43 chars)
static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static std::string B64UrlEncode(const uint8_t* data, size_t len) {
    std::string out;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = uint32_t(data[i]) << 16;
        int rem = int(len - i);
        if (rem > 1) v |= uint32_t(data[i + 1]) << 8;
        if (rem > 2) v |= data[i + 2];
        out += kB64[(v >> 18) & 63];
        out += kB64[(v >> 12) & 63];
        if (rem > 1) out += kB64[(v >> 6) & 63];
        if (rem > 2) out += kB64[v & 63];
    }
    return out;
}
static bool B64UrlDecode(const std::string& s, std::vector<uint8_t>& out) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '-') return 62;
        if (c == '_') return 63;
        return -1;
    };
    out.clear();
    uint32_t acc = 0;
    int bits = 0;
    for (char c : s) {
        int v = val(c);
        if (v < 0) return false;
        acc = (acc << 6) | uint32_t(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(uint8_t(acc >> bits));
        }
    }
    return true;
}

struct ParsedCode { std::string ip; int port; uint8_t secret[32]; };
// Stage 0 damage classes (brief 4.2.1, D6): every failure
// point maps to exactly one named class; validation itself is
// unchanged. Local-only feedback, computed before any network
// traffic and before the net-init check.
static bool ParseCode(const std::string& code, ParsedCode& out,
                      OnlineStatus& reason) {
    // Stranger pass (fix round): a code pasted with spaces
    // or line breaks joins exactly like the clean code -
    // whitespace is stripped here, at the manager boundary,
    // not only in the edit field. The address and port are
    // then judged strictly (a real dotted quad, digits
    // only): lenient parsing turned typos into confusing
    // connect failures instead of an honest BadCode.
    std::string c;
    for (char ch : code)
        if (!isspace((unsigned char)ch)) c += ch;
    size_t hash = c.rfind('#');
    if (hash == std::string::npos) {
        reason = OnlineStatus::BadCodeShort;  // no secret separator
        return false;
    }
    std::string secStr = c.substr(hash + 1);
    if (secStr.size() < 43) {
        reason = OnlineStatus::BadCodeShort;  // cut off
        return false;
    }
    if (secStr.size() > 43) {
        reason = OnlineStatus::BadCodeSecret;  // over-long secret part
        return false;
    }
    size_t colon = c.rfind(':');
    if (colon == std::string::npos || colon > hash) {
        reason = OnlineStatus::BadCodeAddr;
        return false;
    }
    out.ip = c.substr(0, colon);
    std::string portStr = c.substr(colon + 1, hash - colon - 1);
    if (out.ip.empty() || portStr.empty()) {
        reason = OnlineStatus::BadCodeAddr;
        return false;
    }
    unsigned octets[4];
    if (!upnp::ParseIpv4Strict(out.ip, octets)) {
        reason = OnlineStatus::BadCodeAddr;
        return false;
    }
    long p = 0;
    for (char ch : portStr) {
        if (!isdigit((unsigned char)ch)) {
            reason = OnlineStatus::BadCodeAddr;
            return false;
        }
        p = p * 10 + (ch - '0');
        if (p > 65535) {
            reason = OnlineStatus::BadCodeAddr;
            return false;
        }
    }
    if (p < 1024) {
        reason = OnlineStatus::BadCodeAddr;
        return false;
    }
    out.port = int(p);
    std::vector<uint8_t> sec;
    if (!B64UrlDecode(secStr, sec) || sec.size() != 32) {
        if (!sec.empty()) CryptoBurn(sec.data(), sec.size());
        reason = OnlineStatus::BadCodeSecret;  // invalid characters
        return false;
    }
    memcpy(out.secret, sec.data(), 32);
    CryptoBurn(sec.data(), sec.size());
    return true;
}

// ------------------------------------------------------------------
// UPnP: minimal SSDP + SOAP client for the three actions the game
// needs. Deliberately dependency-free; every step is timeout-
// bounded and any failure simply means "no mapping" - hosting
// continues on the LAN address and the UI says so.
namespace upnp {

static std::string LocalIp() {
#ifdef _WIN32
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#else
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#endif
    if (s == OnlineInvalidSock()) return "127.0.0.1";
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    dst.sin_addr.s_addr = inet_addr("8.8.8.8");
    std::string ip = "127.0.0.1";
    if (connect(s, (sockaddr*)&dst, sizeof dst) == 0) {
        sockaddr_in local{};
#ifdef _WIN32
        int len = sizeof local;
#else
        socklen_t len = sizeof local;
#endif
        if (getsockname(s, (sockaddr*)&local, &len) == 0)
            ip = inet_ntoa(local.sin_addr);
    }
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
    return ip;
}

static bool ParseUrl(const std::string& url, std::string& host, int& port, std::string& path) {
    if (url.compare(0, 7, "http://") != 0) return false;
    size_t slash = url.find('/', 7);
    std::string authority = url.substr(7, slash == std::string::npos ? std::string::npos : slash - 7);
    path = slash == std::string::npos ? "/" : url.substr(slash);
    size_t colon = authority.rfind(':');
    if (colon != std::string::npos) {
        host = authority.substr(0, colon);
        // Strict port parse (audit A6): the URL comes from the
        // router, so atoi's wrap-on-overflow could turn a
        // garbled port into a different valid-looking one.
        const char* p = authority.c_str() + colon + 1;
        char* end = nullptr;
        long v = strtol(p, &end, 10);
        if (end == p || *end != '\0' || v < 1 || v > 65535) return false;
        port = int(v);
    } else {
        host = authority;
        port = 80;
    }
    return !host.empty();
}

// One small HTTP request/response over a fresh TCP connection.
static bool Http(const std::string& host, int port, const std::string& request,
                 std::string& response, int timeoutMs) {
    OnlineSock s = OnlineConnect(host.c_str(), uint16_t(port), timeoutMs);
    if (s == OnlineInvalidSock()) return false;
    bool ok = false;
#ifdef _WIN32
    DWORD tv = DWORD(timeoutMs);
    if (setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv,
                   sizeof tv) != 0 ||
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tv,
                   sizeof tv) != 0) {
        OnlineCloseSock(s);
        return false;  // timeout not established: do not block
    }
    ok = send(s, request.data(), int(request.size()), 0) == int(request.size());
#else
    timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    if (setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv) != 0 ||
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv) != 0) {
        OnlineCloseSock(s);
        return false;  // timeout not established: do not block
    }
    ok = send(s, request.data(), request.size(), 0) == (ssize_t)request.size();
#endif
    if (ok) {
        char buf[4096];
        for (;;) {
#ifdef _WIN32
            int n = recv(s, buf, sizeof buf, 0);
#else
            ssize_t n = recv(s, buf, sizeof buf, 0);
#endif
            if (n <= 0) break;
            response.append(buf, size_t(n));
            if (response.size() > 262144) break;
        }
        ok = !response.empty();
    }
    OnlineCloseSock(s);
    return ok;
}

static std::string XmlTag(const std::string& xml, const std::string& tag) {
    std::string open = "<" + tag + ">", close = "</" + tag + ">";
    size_t a = xml.find(open), b = xml.find(close);
    if (a == std::string::npos || b == std::string::npos || b < a) return "";
    return xml.substr(a + open.size(), b - a - open.size());
}

// Pull the LOCATION header out of one SSDP response. Header
// names are case-insensitive; the value runs to end of line.
bool ExtractSsdpLocation(const std::string& resp, std::string& locationOut) {
    for (size_t k = 0; k + 9 <= resp.size(); k++) {
        std::string head = resp.substr(k, 9);
        for (char& c : head) c = char(toupper((unsigned char)c));
        if (head == "LOCATION:") {
            size_t a = resp.find_first_not_of(" \t", k + 9);
            size_t b = resp.find_first_of("\r\n", a);
            if (a != std::string::npos && b != std::string::npos && b > a) {
                locationOut = resp.substr(a, b - a);
                return true;
            }
            return false;
        }
    }
    return false;
}

// Resolve a service's controlURL against the description it
// came from (fix round): an absolute URL stands; a rooted
// path takes the base's origin; a bare relative path takes
// the base's directory. The base is the description's
// <URLBase> when present, else the description URL itself -
// the old code ignored URLBase and always rooted at the
// LOCATION's origin, which mis-resolves gateways that mount
// their control endpoints under a sub-path.
static std::string ResolveControlUrl(const std::string& location,
                                     const std::string& urlBase,
                                     const std::string& rel) {
    if (rel.compare(0, 7, "http://") == 0) return rel;
    std::string base = urlBase.empty() ? location : urlBase;
    std::string host, path;
    int port = 80;
    if (!ParseUrl(base, host, port, path)) {
        if (!ParseUrl(location, host, port, path)) return "";
    }
    std::string origin = "http://" + host + ":" + std::to_string(port);
    if (!rel.empty() && rel[0] == '/') return origin + rel;
    size_t slash = path.rfind('/');
    std::string dir = slash == std::string::npos ? "/" : path.substr(0, slash + 1);
    return origin + dir + rel;
}

// Every WAN connection service a gateway description offers
// (fix round): all <service> blocks whose type names
// WANIPConnection or WANPPPConnection, any version - the
// old substring search saw only ":1" services and stopped
// at the first, so a PPP-only or v2 gateway read as "no
// service". WANIP candidates come first (the common case);
// the caller probes each in turn, so an inert service on a
// PPPoE router costs one probe, not the whole attempt.
//
// Mapping-table identity (delta-2/delta-3 rounds): a port
// mapping configures forwarding on the external interface
// of its particular WANConnectionDevice (WANIPConnection
// spec), and one root gateway may contain several
// WANConnectionDevice instances (two ISPs, two DSL PVCs),
// each with its own mapping table. A service therefore
// carries a non-empty identity only when ALL of these
// hold: the <service> sits in the <serviceList> of a
// device whose <deviceType> is the canonical
// urn:schemas-upnp-org:device:WANConnectionDevice:<n>
// (numeric version, delta-4 round), and
// that device has a determinable UDN. Every other
// placement - under the root InternetGatewayDevice, under
// a WANDevice, outside any serviceList, deviceType
// missing or different - yields an EMPTY identity: the
// candidate may still be probed for its own mapping, but
// it can never prove a shared table, so sibling
// resolution against it is refused and any outstanding
// record is retained.
//
// The description is read by a bounded XML tokenizer, not
// by substring search (delta-3 round): comments, CDATA
// sections, processing instructions and DOCTYPE
// declarations are lexed as what they are, so markup-
// looking text inside them is never mistaken for
// elements - a commented-out <UDN> cannot name a device,
// and a <service> inside CDATA is character data, not a
// discovered service. Unterminated constructs stop the
// tokenization: regions past the failure are never
// interpreted, and identities that would need them stay
// unproven.
//
// Nesting is strict (delta-4 round): a closing tag must
// match the innermost open element exactly, and its
// syntax admits only XML whitespace between the name
// and '>'. A mismatched or malformed close stops the
// interpretation at that point - intervening frames are
// never implicitly closed, so a <service> without its
// own </service> is never recorded, however complete
// its fields look. Elements fully closed before the
// malformed region stand; nothing after it is read.
//
// Entity references fail closed (delta-5 round): the
// tokenizer skips DOCTYPE declarations, so DTD-declared
// entities are unknowable and must never be guessed.
// Captured text decodes only the references that need
// no DTD - the five predefined entities (&amp; &lt;
// &gt; &apos; &quot;) and numeric character references
// (&#NN; / &#xHH;, decoded to UTF-8 after validating
// the code point as an XML Char). Any other named
// entity, a bare '&' that forms no valid reference, or
// an invalid numeric reference marks its field
// UNRESOLVED: an unresolved UDN or deviceType yields an
// empty identity (two descriptions may spell the same
// "&connection;" for different UUIDs - treating the
// spelling as the value would forge a shared-table
// match), an unresolved serviceType is not a recognised
// WAN service, and an unresolved controlURL keeps an
// empty identity and never reaches the mapping/claim
// path. CDATA content is literal character data: no
// reference processing applies inside it, so a UDN
// written in CDATA is taken exactly as written.
//
// The DOCTYPE skipper itself is comment- and PI-aware
// (delta-6 round): comments and processing
// instructions are legal inside a DTD internal subset
// and are skipped as opaque regions wherever they
// appear in the declaration, so a ']' or '>' inside
// one cannot move the bracket depth or end the
// DOCTYPE early. Without this, tokenization could
// resume inside a DTD comment and a commented-out
// fake WANConnectionDevice - canonical type, UDN,
// properly closed service - would earn a real
// mapping-table identity. An unterminated comment or
// PI inside the declaration fails closed, keeping
// only the proven prefix.
namespace {

struct XmlTok {
    enum Kind { Open, Close, SelfClose, Text } kind;
    std::string name; // element name (Open/Close/SelfClose)
    std::string text; // character data (Text)
    bool literal = false; // Text from CDATA: no reference
                          // processing (delta-5 round)
};

bool XmlNameStart(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           c == '_' || c == ':';
}
bool XmlNameChar(char c) {
    return XmlNameStart(c) || (c >= '0' && c <= '9') ||
           c == '-' || c == '.';
}

// Lex a description into element/text tokens. Stops at
// the first unterminated or malformed construct, keeping
// the tokens gathered so far; the interpreter treats the
// unlexed remainder as unproven territory.
void XmlTokenize(const std::string& xml, std::vector<XmlTok>& out) {
    out.clear();
    const size_t kMaxTokens = 65536;
    const size_t n = xml.size();
    size_t pos = 0;
    auto startsWith = [&](const char* s) {
        size_t len = std::strlen(s);
        return pos + len <= n && xml.compare(pos, len, s) == 0;
    };
    while (pos < n && out.size() < kMaxTokens) {
        if (xml[pos] != '<') {
            size_t lt = xml.find('<', pos);
            if (lt == std::string::npos) lt = n;
            out.push_back({XmlTok::Text, "", xml.substr(pos, lt - pos)});
            pos = lt;
            continue;
        }
        if (startsWith("<!--")) {
            size_t end = xml.find("-->", pos + 4);
            if (end == std::string::npos) return;
            pos = end + 3;
            continue;
        }
        if (startsWith("<![CDATA[")) {
            size_t end = xml.find("]]>", pos + 9);
            if (end == std::string::npos) return;
            // CDATA is character data: it feeds text
            // capture like ordinary text, but its content
            // is never markup and never reference-decoded
            // (delta-5 round: literal flag).
            out.push_back({XmlTok::Text, "",
                           xml.substr(pos + 9, end - (pos + 9)), true});
            pos = end + 3;
            continue;
        }
        if (startsWith("<?")) {
            size_t end = xml.find("?>", pos + 2);
            if (end == std::string::npos) return;
            pos = end + 2;
            continue;
        }
        if (startsWith("<!DOCTYPE")) {
            // Skip to the closing '>', honouring quoted
            // strings and a bracketed internal subset.
            // Comments and processing instructions are
            // legal inside the subset - and anywhere else
            // in the declaration - and are skipped as
            // opaque regions (delta-6 round): a ']' or
            // '>' inside one must not move the bracket
            // depth or end the DOCTYPE early, or
            // tokenization would resume inside the
            // comment and a commented-out fake device
            // could earn a real identity. An unterminated
            // comment or PI fails closed, like every
            // other unterminated construct.
            size_t q = pos + 9;
            int brackets = 0;
            char quote = '\0';
            bool closed = false;
            for (; q < n; q++) {
                char c = xml[q];
                if (quote) {
                    if (c == quote) quote = '\0';
                    continue;
                }
                if (c == '<' && q + 4 <= n &&
                    xml.compare(q, 4, "<!--") == 0) {
                    size_t end = xml.find("-->", q + 4);
                    if (end == std::string::npos) return;
                    q = end + 2; // loop step moves past '>'
                    continue;
                }
                if (c == '<' && q + 2 <= n &&
                    xml.compare(q, 2, "<?") == 0) {
                    size_t end = xml.find("?>", q + 2);
                    if (end == std::string::npos) return;
                    q = end + 1; // loop step moves past '>'
                    continue;
                }
                if (c == '"' || c == '\'') {
                    quote = c;
                } else if (c == '[') {
                    brackets++;
                } else if (c == ']') {
                    if (brackets > 0) brackets--;
                } else if (c == '>' && brackets == 0) {
                    closed = true;
                    break;
                }
            }
            if (!closed) return;
            pos = q + 1;
            continue;
        }
        if (startsWith("</")) {
            size_t q = pos + 2;
            if (q >= n || !XmlNameStart(xml[q])) return;
            size_t nameEnd = q;
            while (nameEnd < n && XmlNameChar(xml[nameEnd])) nameEnd++;
            // Closing-tag grammar (delta-4 round): after
            // the element name only XML whitespace may
            // precede '>'. Anything else (</device
            // garbage>) is a lexical error: stop here,
            // keeping only the proven prefix.
            size_t gt = nameEnd;
            while (gt < n && (xml[gt] == ' ' || xml[gt] == '\t' ||
                              xml[gt] == '\r' || xml[gt] == '\n'))
                gt++;
            if (gt >= n || xml[gt] != '>') return;
            out.push_back({XmlTok::Close,
                           xml.substr(q, nameEnd - q), ""});
            pos = gt + 1;
            continue;
        }
        // Open or self-closing tag. Anything else after
        // '<' is malformed markup: stop.
        size_t q = pos + 1;
        if (q >= n || !XmlNameStart(xml[q])) return;
        size_t nameEnd = q;
        while (nameEnd < n && XmlNameChar(xml[nameEnd])) nameEnd++;
        std::string name = xml.substr(q, nameEnd - q);
        // Scan attributes to '>', skipping quoted values
        // (a '>' inside quotes does not end the tag).
        char quote = '\0';
        bool closed = false, selfClose = false;
        size_t gt = nameEnd;
        for (; gt < n; gt++) {
            char c = xml[gt];
            if (quote) {
                if (c == quote) quote = '\0';
            } else if (c == '"' || c == '\'') {
                quote = c;
            } else if (c == '>') {
                closed = true;
                size_t b = gt;
                while (b > nameEnd &&
                       (xml[b - 1] == ' ' || xml[b - 1] == '\t' ||
                        xml[b - 1] == '\r' || xml[b - 1] == '\n'))
                    b--;
                selfClose = b > nameEnd && xml[b - 1] == '/';
                break;
            } else if (c == '<') {
                return; // '<' inside a tag: malformed
            }
        }
        if (!closed) return;
        out.push_back({selfClose ? XmlTok::SelfClose : XmlTok::Open,
                       name, ""});
        pos = gt + 1;
    }
}

std::string XmlTrim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Reference decoding for captured text (delta-5 round).
// Only DTD-free references decode: the five predefined
// entities and numeric character references. Everything
// else - a DTD-declared named entity (the tokenizer
// skips DOCTYPEs, so its value is unknowable), a bare
// '&' forming no valid reference, a numeric reference
// whose code point is not an XML Char (0, surrogates,
// > 0x10FFFF, other forbidden controls, malformed
// digits) - marks the field unresolved, and the caller
// fails closed on it. CDATA tokens bypass this entirely:
// their content is literal.
bool XmlIsChar(uint32_t cp) {
    return cp == 0x9 || cp == 0xA || cp == 0xD ||
           (cp >= 0x20 && cp <= 0xD7FF) ||
           (cp >= 0xE000 && cp <= 0xFFFD) ||
           (cp >= 0x10000 && cp <= 0x10FFFF);
}

void XmlAppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

// Decode one ordinary (non-CDATA) text token into out.
// On the first unresolvable reference, sets unresolved
// and stops: the field's value is unproven, and no
// partial decoding of it may be trusted.
void XmlDecodeText(const std::string& s, std::string& out,
                   bool& unresolved) {
    const size_t n = s.size();
    size_t i = 0;
    while (i < n) {
        if (s[i] != '&') {
            out += s[i];
            i++;
            continue;
        }
        // Numeric character reference: &#NN; or &#xHH;
        // (XML admits lowercase 'x' only).
        if (i + 1 < n && s[i + 1] == '#') {
            size_t j = i + 2;
            bool hex = false;
            if (j < n && s[j] == 'x') { hex = true; j++; }
            const size_t digitsBegin = j;
            uint64_t value = 0;
            bool overflow = false;
            for (; j < n; j++) {
                char c = s[j];
                int digit;
                if (c >= '0' && c <= '9') digit = c - '0';
                else if (hex && c >= 'a' && c <= 'f') digit = c - 'a' + 10;
                else if (hex && c >= 'A' && c <= 'F') digit = c - 'A' + 10;
                else break;
                value = value * (hex ? 16u : 10u) + uint64_t(digit);
                if (value > 0x10FFFF) overflow = true;
            }
            if (j == digitsBegin || j >= n || s[j] != ';' || overflow ||
                !XmlIsChar(uint32_t(value))) {
                unresolved = true;
                return;
            }
            XmlAppendUtf8(out, uint32_t(value));
            i = j + 1;
            continue;
        }
        // Named reference: only the five predefined
        // entities resolve without a DTD.
        size_t j = i + 1;
        if (j >= n || !XmlNameStart(s[j])) {
            unresolved = true; // bare '&': malformed, fail closed
            return;
        }
        const size_t nameBegin = j;
        while (j < n && XmlNameChar(s[j])) j++;
        if (j >= n || s[j] != ';') {
            unresolved = true;
            return;
        }
        const std::string name = s.substr(nameBegin, j - nameBegin);
        if (name == "amp") out += '&';
        else if (name == "lt") out += '<';
        else if (name == "gt") out += '>';
        else if (name == "apos") out += '\'';
        else if (name == "quot") out += '"';
        else {
            unresolved = true; // DTD-declared: value unknowable
            return;
        }
        i = j + 1;
    }
}

// A deviceType names a WANConnectionDevice only in the
// canonical UPnP form (delta-4 round):
// urn:schemas-upnp-org:device:WANConnectionDevice:<n>
// with a numeric version (digits only - UPnP device
// versions are integers, so "1.0" is not accepted).
// Surrounding whitespace is trimmed, as the capture
// already does. A token appearing anywhere else -
// urn:unrelated:device:WANConnectionDevice:1, a missing
// version, a non-numeric version - does not qualify.
bool IsWanConnectionDeviceType(const std::string& deviceType) {
    const std::string t = XmlTrim(deviceType);
    const std::string prefix =
        "urn:schemas-upnp-org:device:WANConnectionDevice:";
    if (t.compare(0, prefix.size(), prefix) != 0) return false;
    if (t.size() == prefix.size()) return false;
    for (size_t i = prefix.size(); i < t.size(); i++)
        if (t[i] < '0' || t[i] > '9') return false;
    return true;
}

struct DescDevice {
    std::string udn;        // first <UDN> direct child, decoded+trimmed
    std::string deviceType; // first <deviceType> direct child, decoded+trimmed
    bool hasUdn = false;
    bool hasType = false;
    bool udnUnresolved = false;  // UDN carried an unresolved
                                 // reference (delta-5): no identity
    bool typeUnresolved = false; // deviceType likewise
};

struct DescService {
    std::string rel;  // controlURL, decoded (or as written when
                      // unresolved), trimmed
    std::string type; // serviceType, decoded+trimmed
    int deviceIdx;    // containing device when properly in
                      // its serviceList, else -1
    bool isIp;
    bool ctrlUnresolved = false; // controlURL carried an
                                 // unresolved reference
};

// Walk a tokenized description: collect device records
// (UDN + deviceType per <device>), WAN services with
// their containment, the first URLBase, and the root
// device's index. Services are recorded only at their
// own </service>, matched against the innermost open
// frame (delta-4 round); a service left open by
// malformed input is dropped, never half-attributed,
// and a mismatched close ends the walk with whatever
// was fully closed before it.
void ParseDescriptionTokens(const std::string& desc,
                            std::vector<DescDevice>& devices,
                            std::vector<DescService>& services,
                            std::string& urlBase,
                            bool& urlBaseUnresolved,
                            int& rootDeviceIdx) {
    devices.clear();
    services.clear();
    urlBase.clear();
    urlBaseUnresolved = false;
    rootDeviceIdx = -1;
    bool urlBaseSet = false;
    std::vector<XmlTok> toks;
    XmlTokenize(desc, toks);

    struct Frame {
        enum Kind { Generic, Device, ServiceList, Service, Capture } kind;
        std::string name;
        int deviceIdx = -1;    // Device: own index;
                               // ServiceList: parent device
        int captureDevice = -1; // Capture: parent device
        std::string text;       // Capture: decoded character data
        std::string rawText;    // Capture: text as written
                                // (unresolved controlURL probe)
        bool textUnresolved = false; // Capture: a reference
                                     // could not be resolved
        std::string svcType;    // Service: captured fields
        std::string svcCtrl;
        std::string svcCtrlRaw;
        bool svcTypeSet = false;
        bool svcCtrlSet = false;
        bool svcTypeUnresolved = false;
        bool svcCtrlUnresolved = false;
        int svcDevice = -1;     // Service: containing device
    };
    const size_t kMaxDepth = 128;
    std::vector<Frame> stack;

    auto closeFrame = [&](const Frame& f) {
        if (f.kind == Frame::Capture) {
            if (f.name == "UDN" && f.captureDevice >= 0) {
                DescDevice& d = devices[size_t(f.captureDevice)];
                if (!d.hasUdn) {
                    // An unresolved UDN is no identity at
                    // all (delta-5): the spelling of a
                    // reference is not its value.
                    d.udn = f.textUnresolved ? "" : XmlTrim(f.text);
                    d.udnUnresolved = f.textUnresolved;
                    d.hasUdn = true;
                }
            } else if (f.name == "deviceType" && f.captureDevice >= 0) {
                DescDevice& d = devices[size_t(f.captureDevice)];
                if (!d.hasType) {
                    d.deviceType = f.textUnresolved ? "" : XmlTrim(f.text);
                    d.typeUnresolved = f.textUnresolved;
                    d.hasType = true;
                }
            } else if (f.name == "URLBase" && !urlBaseSet) {
                urlBase = f.textUnresolved ? "" : XmlTrim(f.text);
                urlBaseUnresolved = f.textUnresolved;
                urlBaseSet = true;
            }
            // serviceType/controlURL are assigned by the
            // Service frame below via the stack walk in
            // the Close handling (parent lookup).
        } else if (f.kind == Frame::Service) {
            // An unresolved serviceType is not a
            // recognised WAN service (delta-5): what it
            // would expand to is unknowable here.
            if (f.svcTypeUnresolved) return;
            bool isIp = f.svcType.find("WANIPConnection") !=
                        std::string::npos;
            bool isPpp = f.svcType.find("WANPPPConnection") !=
                         std::string::npos;
            if (!isIp && !isPpp) return;
            // An unresolved controlURL is probed as
            // written (it will simply fail) but never
            // claimed; the candidate carries the flag.
            std::string rel = XmlTrim(f.svcCtrlUnresolved
                                          ? f.svcCtrlRaw
                                          : f.svcCtrl);
            if (rel.empty()) return;
            // Resolution against URLBase happens after
            // the walk: URLBase is a whole-document
            // property, wherever it sits.
            services.push_back({rel, XmlTrim(f.svcType),
                                f.svcDevice, isIp,
                                f.svcCtrlUnresolved});
        }
    };

    for (const XmlTok& tok : toks) {
        if (tok.kind == XmlTok::Text) {
            // Character data feeds the innermost open
            // capture element, if any. Ordinary text is
            // reference-decoded (delta-5); CDATA is
            // literal and bypasses decoding. The raw
            // spelling is kept alongside for the
            // unresolved-controlURL probe path.
            for (size_t k = stack.size(); k-- > 0;) {
                if (stack[k].kind == Frame::Capture) {
                    stack[k].rawText += tok.text;
                    if (tok.literal) {
                        stack[k].text += tok.text;
                    } else if (!stack[k].textUnresolved) {
                        XmlDecodeText(tok.text, stack[k].text,
                                      stack[k].textUnresolved);
                    }
                    break;
                }
            }
            continue;
        }
        if (tok.kind == XmlTok::Close) {
            // Strict nesting (delta-4 round): a closing
            // tag must match the innermost open frame
            // exactly. A mismatch - including a close
            // with nothing open - stops the
            // interpretation here: intervening frames
            // are NOT implicitly closed, so an unclosed
            // <service> is never finalized by a later
            // </serviceList> or </device>. Elements
            // fully closed before this point stand;
            // nothing after the malformed region is
            // interpreted.
            if (stack.empty() || stack.back().name != tok.name)
                break;
            Frame f = stack.back();
            stack.pop_back();
            if (f.kind == Frame::Capture &&
                (f.name == "serviceType" ||
                 f.name == "controlURL") &&
                !stack.empty() &&
                stack.back().kind == Frame::Service) {
                Frame& svc = stack.back();
                // First field wins, unresolved or not: a
                // later duplicate must not launder an
                // unresolved first value into a proven one.
                if (f.name == "serviceType" && !svc.svcTypeSet) {
                    svc.svcType = f.text;
                    svc.svcTypeUnresolved = f.textUnresolved;
                    svc.svcTypeSet = true;
                }
                if (f.name == "controlURL" && !svc.svcCtrlSet) {
                    svc.svcCtrl = f.text;
                    svc.svcCtrlRaw = f.rawText;
                    svc.svcCtrlUnresolved = f.textUnresolved;
                    svc.svcCtrlSet = true;
                }
            }
            closeFrame(f);
            continue;
        }
        // Open / SelfClose.
        if (stack.size() >= kMaxDepth) break; // fail safe
        Frame f;
        f.name = tok.name;
        if (tok.name == "device") {
            f.kind = Frame::Device;
            f.deviceIdx = int(devices.size());
            devices.push_back(DescDevice{});
            if (rootDeviceIdx < 0) rootDeviceIdx = f.deviceIdx;
        } else if (tok.name == "serviceList") {
            f.kind = Frame::ServiceList;
            f.deviceIdx = !stack.empty() &&
                                  stack.back().kind == Frame::Device
                              ? stack.back().deviceIdx
                              : -1;
        } else if (tok.name == "service") {
            f.kind = Frame::Service;
            // Proper containment: this serviceList's
            // parent is the device frame directly below.
            if (stack.size() >= 2 &&
                stack.back().kind == Frame::ServiceList &&
                stack[stack.size() - 2].kind == Frame::Device &&
                stack.back().deviceIdx ==
                    stack[stack.size() - 2].deviceIdx &&
                stack.back().deviceIdx >= 0)
                f.svcDevice = stack.back().deviceIdx;
        } else if (tok.name == "UDN" || tok.name == "deviceType" ||
                   tok.name == "serviceType" ||
                   tok.name == "controlURL" ||
                   tok.name == "URLBase") {
            f.kind = Frame::Capture;
            f.captureDevice = !stack.empty() &&
                                      stack.back().kind == Frame::Device
                                  ? stack.back().deviceIdx
                                  : -1;
        } else {
            f.kind = Frame::Generic;
        }
        if (tok.kind == XmlTok::SelfClose) {
            // A self-closing capture assigns empty text;
            // a self-closing service has no type and is
            // dropped by closeFrame like any typeless one.
            closeFrame(f);
        } else {
            stack.push_back(f);
        }
    }
}

} // namespace

bool ParseDescriptionServices(const std::string& desc, const std::string& location,
                              std::vector<UpnpCandidate>& out) {
    out.clear();
    std::vector<DescDevice> devices;
    std::vector<DescService> services;
    std::string urlBase;
    bool urlBaseUnresolved = false;
    int rootDeviceIdx = -1;
    ParseDescriptionTokens(desc, devices, services,
                           urlBase, urlBaseUnresolved,
                           rootDeviceIdx);
    std::string rootId = rootDeviceIdx >= 0
                             ? devices[size_t(rootDeviceIdx)].udn
                             : "";
    for (int pass = 0; pass < 2; pass++) {
        for (const DescService& s : services) {
            if ((pass == 0) != s.isIp) continue;
            std::string ctrl = ResolveControlUrl(location, urlBase, s.rel);
            if (ctrl.empty()) continue;
            // An unresolved URLBase leaves every
            // non-absolute controlURL unresolved too: its
            // true base is unknowable, so the resolved
            // form is probe-only (delta-5).
            const bool ctrlUnresolved =
                s.ctrlUnresolved ||
                (urlBaseUnresolved &&
                 s.rel.compare(0, 7, "http://") != 0);
            std::string connId;
            if (s.deviceIdx >= 0 && !ctrlUnresolved) {
                const DescDevice& d = devices[size_t(s.deviceIdx)];
                // Non-empty identity only for a verified
                // WANConnectionDevice with a resolved UDN
                // and a resolved canonical deviceType.
                if (d.hasUdn && !d.udnUnresolved && !d.udn.empty() &&
                    !d.typeUnresolved &&
                    IsWanConnectionDeviceType(d.deviceType))
                    connId = d.udn;
            }
            out.push_back({ctrl, s.type, connId, rootId,
                           ctrlUnresolved});
        }
    }
    return !out.empty();
}

std::string ParseDescriptionDeviceId(const std::string& desc) {
    std::vector<DescDevice> devices;
    std::vector<DescService> services;
    std::string urlBase;
    bool urlBaseUnresolved = false;
    int rootDeviceIdx = -1;
    ParseDescriptionTokens(desc, devices, services,
                           urlBase, urlBaseUnresolved,
                           rootDeviceIdx);
    // An unresolved root UDN is stored empty: the
    // spelling of a reference names nothing (delta-5).
    return rootDeviceIdx >= 0
               ? devices[size_t(rootDeviceIdx)].udn
               : "";
}

// SSDP discovery (fix round, 17 Dec 2026). The old code
// sent ONE M-SEARCH and stopped at the first LOCATION: a
// single lost UDP packet - on a router whose UPnP log
// proves AddPortMapping works - read as total failure.
// Now: up to three M-SEARCH rounds (IGD:2 and IGD:1 each),
// collecting every LOCATION that answers within the round;
// rounds stop early once any gateway has answered, so the
// working-router path stays fast. A final ssdp:all round
// covers gateways that ignore the IGD search targets. The
// socket binds to the LAN interface (LocalIp) and sends on
// it explicitly - on a multi-adapter Windows machine
// (Tailscale, VPNs) an unbound multicast can leave by the
// wrong interface and hear nothing. Every discovered
// description is fetched and every WAN service it offers
// becomes a candidate for the caller to probe in turn.
static bool DiscoverCandidates(std::vector<UpnpCandidate>& candidates,
                               UpnpFailReason& reason) {
    candidates.clear();
    reason = UpnpFailReason::NoGateway;
#ifdef _WIN32
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#else
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#endif
    if (s == OnlineInvalidSock()) return false;
    std::string local = LocalIp();
    {
        sockaddr_in bindAddr{};
        bindAddr.sin_family = AF_INET;
        bindAddr.sin_port = 0;
        bindAddr.sin_addr.s_addr = inet_addr(local.c_str());
        bind(s, (sockaddr*)&bindAddr, sizeof bindAddr); // best effort: an unbound socket still works on single-adapter machines
        in_addr ifAddr{};
        ifAddr.s_addr = inet_addr(local.c_str());
#ifdef _WIN32
        setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, (const char*)&ifAddr, sizeof ifAddr);
#else
        setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, &ifAddr, sizeof ifAddr);
#endif
    }
    sockaddr_in mcast{};
    mcast.sin_family = AF_INET;
    mcast.sin_port = htons(1900);
    mcast.sin_addr.s_addr = inet_addr("239.255.255.250");
    auto sendSearch = [&](const char* st) {
        std::string search =
            "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\n"
            "MAN: \"ssdp:discover\"\r\nMX: 1\r\nST: ";
        search += st;
        search += "\r\n\r\n";
        sendto(s, search.data(), int(search.size()), 0, (sockaddr*)&mcast, sizeof mcast);
    };
    std::vector<std::string> locations;
    auto nowMs = []() {
        return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
    };
    auto collectRound = [&](int windowMs) {
        // Poll in short slices until the round's window
        // closes, so late answers in the same round count.
        uint64_t deadline = nowMs() + uint64_t(windowMs);
        char buf[2048];
        while (nowMs() < deadline) {
#ifdef _WIN32
            DWORD tvWin = 150;
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tvWin, sizeof tvWin);
            int n = recv(s, buf, sizeof buf - 1, 0);
#else
            timeval tv{0, 150000};
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            ssize_t n = recv(s, buf, sizeof buf - 1, 0);
#endif
            if (n <= 0) continue;
            std::string loc;
            if (!ExtractSsdpLocation(std::string(buf, size_t(n)), loc)) continue;
            bool seen = false;
            for (const std::string& l : locations) if (l == loc) seen = true;
            if (!seen) locations.push_back(loc);
        }
    };
    for (int round = 0; round < 3 && locations.empty(); round++) {
        sendSearch("urn:schemas-upnp-org:device:InternetGatewayDevice:2");
        sendSearch("urn:schemas-upnp-org:device:InternetGatewayDevice:1");
        collectRound(800);
    }
    if (locations.empty()) {
        sendSearch("ssdp:all");
        collectRound(1000);
    }
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
    if (locations.empty()) return false; // reason stays NoGateway
    bool anyDescription = false;
    for (const std::string& location : locations) {
        std::string host, path;
        int port;
        if (!ParseUrl(location, host, port, path)) continue;
        std::string req = "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n";
        std::string desc;
        if (!Http(host, port, req, desc, 1500)) continue;
        anyDescription = true;
        std::vector<UpnpCandidate> svcs;
        ParseDescriptionServices(desc, location, svcs);
        for (auto& sv : svcs) {
            bool seen = false;
            for (auto& c : candidates)
                if (c.controlUrl == sv.controlUrl && c.serviceType == sv.serviceType) seen = true;
            if (!seen) candidates.push_back(sv);
        }
        if (candidates.size() >= 4) break; // probing is bounded; four candidates cover real gateways
    }
    if (candidates.empty()) {
        reason = anyDescription ? UpnpFailReason::NoService
                                : UpnpFailReason::ServiceUnusable;
        return false;
    }
    reason = UpnpFailReason::NoFailure;
    return true;
}

// Three distinguishable SOAP outcomes (Round 6 review): a
// bare bool cannot tell "the router answered with a fault"
// from "the router could not be reached", and ownership
// decisions depend on the difference.
enum class SoapOutcome { Ok, Fault, Fail };

static SoapOutcome SoapCall(const std::string& controlUrl, const std::string& serviceType,
                            const std::string& action, const std::string& args,
                            std::string& outBody, int& faultCode) {
    faultCode = 0;
    std::string host, path;
    int port;
    if (!ParseUrl(controlUrl, host, port, path)) return SoapOutcome::Fail;
    std::string body = "<?xml version=\"1.0\"?>\r\n"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
        "<s:Body><u:" + action + " xmlns:u=\"" + serviceType + "\">" + args +
        "</u:" + action + "></s:Body></s:Envelope>";
    std::string req = "POST " + path + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) +
        "\r\nContent-Type: text/xml; charset=\"utf-8\"\r\n"
        "SOAPAction: \"" + serviceType + "#" + action + "\"\r\n"
        "Content-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
    std::string resp;
    if (!Http(host, port, req, resp, 2000)) return SoapOutcome::Fail;
    outBody = resp;
    // The status line decides (fix round): "200 OK" anywhere
    // in the body could be echoed text, and a fault without
    // an <errorCode> is still an explicit refusal - Fault
    // with code 0 - not a transport failure. Ownership
    // decisions hang on that difference.
    int status = 0;
    if (resp.compare(0, 5, "HTTP/") == 0) {
        size_t sp = resp.find(' ');
        if (sp != std::string::npos) status = atoi(resp.c_str() + sp + 1);
    }
    if (status == 200) return SoapOutcome::Ok;
    std::string code = XmlTag(resp, "errorCode");
    if (!code.empty()) {
        faultCode = atoi(code.c_str());
        return SoapOutcome::Fault;
    }
    if (status >= 400 && resp.find("Fault") != std::string::npos)
        return SoapOutcome::Fault;  // refused, code unreported
    return SoapOutcome::Fail;
}

static bool Soap(const std::string& controlUrl, const std::string& serviceType,
                 const std::string& action, const std::string& args, std::string& outBody) {
    int faultCode = 0;
    return SoapCall(controlUrl, serviceType, action, args, outBody, faultCode) ==
           SoapOutcome::Ok;
}

struct Mapping {
    bool active = false;
    std::string controlUrl, serviceType;
    // The mapping-table identity of the endpoint that
    // created this record: the UDN of its
    // WANConnectionDevice. Record resolution may verify
    // against a different endpoint ONLY when that endpoint
    // carries the same connectionDeviceId (same connection
    // device, same mapping table) - another connection
    // device's NotFound proves nothing about this record,
    // even under the same root gateway (ChatGPT delta-2
    // round). Empty = unproven; never a shared-table proof.
    std::string connectionDeviceId;
    int externalPort = 0;
    // What the mapping forwards TO, recorded at creation: the
    // ownership identity re-verified before any deletion
    // (Round 5 review - a successful AddPortMapping alone does
    // not prove the entry did not already exist).
    std::string internalClient;
    int internalPort = 0;
    // Finite lease (Batch 1A): the mapping expires on its own
    // if the process dies without teardown - a permanent
    // (lease 0) forward must never be the crash outcome.
    // leaseSeconds 0 means the remaining lease is unknown
    // (a claimed stale entry not yet re-adopted); Staunton
    // never creates a permanent mapping (owner policy).
    int leaseSeconds = 0;
    uint64_t renewAtMs = 0;  // next renewal, on the poll clock
    // Pending cleanup: the session ended but removal could
    // not be confirmed. Retried with backoff while the app
    // runs; NEVER renewed (renewing an abandoned mapping
    // would defeat the finite lease - 1A review, blocker 1).
    bool pendingCleanup = false;
    uint64_t nextRetryMs = 0;
    uint64_t retryBackoffMs = 30000;
    // Session-unique marker placed in the entry's description
    // at creation (Round 6 review): client+port alone do not
    // uniquely identify OUR entry - another application could
    // forward to the same machine and port - so deletion also
    // requires this marker to match.
    std::string description;
    // Ambiguous re-adoption (lost response): the entry may
    // still carry the stale marker (description) or may have
    // taken this session's (altDescription). Ownership checks
    // accept either until a query resolves which is present.
    std::string altDescription;
    bool lostFlag = false;  // renewal found it replaced/disabled
    bool lostReported = false;   // the loss was surfaced; a later
    bool restoredFlag = false;   // verified renewal restores it (1B)
};
static Mapping gMapping;

bool ParseSpecificMappingEntry(const std::string& body,
                               std::string& clientOut, int& portOut,
                               std::string& descOut, bool* enabledOut) {
    clientOut = XmlTag(body, "NewInternalClient");
    std::string p = XmlTag(body, "NewInternalPort");
    descOut = XmlTag(body, "NewPortMappingDescription");
    if (enabledOut) {
        // A disabled entry forwards nothing, whatever its
        // client/port/description say (1A review).
        std::string e = XmlTag(body, "NewEnabled");
        *enabledOut = (e == "1" || e == "true");
    }
    if (clientOut.empty() || p.empty()) return false;
    portOut = atoi(p.c_str());
    return portOut > 0;
}

MappingQuery ClassifySpecificEntry(bool answered, bool ok, int faultCode,
                                   const std::string& body,
                                   std::string& clientOut, int& portOut,
                                   std::string& descOut, bool* enabledOut) {
    if (!answered) return MappingQuery::Unknown;
    if (ok)
        return ParseSpecificMappingEntry(body, clientOut, portOut, descOut,
                                         enabledOut)
                   ? MappingQuery::Found
                   : MappingQuery::Unknown;
    // NotFound is claimed ONLY for the recognised UPnP fault
    // 714 (NoSuchEntryInArray). Any other fault, and any
    // unrecognisable response, is Unknown - never evidence
    // that the port is free or the entry is gone.
    if (faultCode == 714) return MappingQuery::NotFound;
    return MappingQuery::Unknown;
}

static MappingQuery QuerySpecificMapping(const std::string& controlUrl,
                                         const std::string& serviceType,
                                         int externalPort,
                                         std::string& clientOut, int& portOut,
                                         std::string& descOut,
                                         bool* enabledOut = nullptr) {
    char args[256];
    snprintf(args, sizeof args,
             "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort>"
             "<NewProtocol>TCP</NewProtocol>", externalPort);
    std::string body;
    int faultCode = 0;
    SoapOutcome oc = SoapCall(controlUrl, serviceType,
                              "GetSpecificPortMappingEntry", args, body, faultCode);
    return ClassifySpecificEntry(oc != SoapOutcome::Fail,
                                 oc == SoapOutcome::Ok, faultCode, body,
                                 clientOut, portOut, descOut, enabledOut);
}

// The same query with the raw outcome exposed: record
// resolution distinguishes "the router answered with a
// fault" (ownership unproven, refuse) from "the router did
// not answer at all" (the recorded control URL may be
// dead - fall back to the candidate's own queries).
static MappingQuery QuerySpecificMappingEx(const std::string& controlUrl,
                                           const std::string& serviceType,
                                           int externalPort,
                                           std::string& clientOut, int& portOut,
                                           std::string& descOut,
                                           bool* enabledOut,
                                           SoapOutcome& ocOut, int& faultOut) {
    char args[256];
    snprintf(args, sizeof args,
             "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort>"
             "<NewProtocol>TCP</NewProtocol>", externalPort);
    std::string body;
    faultOut = 0;
    ocOut = SoapCall(controlUrl, serviceType,
                     "GetSpecificPortMappingEntry", args, body, faultOut);
    return ClassifySpecificEntry(ocOut != SoapOutcome::Fail,
                                 ocOut == SoapOutcome::Ok, faultOut, body,
                                 clientOut, portOut, descOut, enabledOut);
}

// Walk the router's mapping table by index looking for our
// external port (fix round). Some gateways answer the
// specific query with a generic fault (501 and friends)
// while the generic query works fine; the scan decides
// what the specific query could not. Fault 713/714 ends
// the table (scan complete); any other fault or a lost
// answer aborts as inconclusive. Bounded at 64 entries -
// a gateway with more mappings than that keeps its
// mystery, and the caller proceeds on the Add+verify path.
static MappingQuery ScanGenericMappings(const std::string& controlUrl,
                                        const std::string& serviceType,
                                        int externalPort,
                                        std::string& clientOut, int& portOut,
                                        std::string& descOut,
                                        bool* enabledOut) {
    for (int idx = 0; idx < 64; idx++) {
        char args[128];
        snprintf(args, sizeof args,
                 "<NewPortMappingIndex>%d</NewPortMappingIndex>", idx);
        std::string body;
        int faultCode = 0;
        SoapOutcome oc = SoapCall(controlUrl, serviceType,
                                  "GetGenericPortMappingEntry", args, body,
                                  faultCode);
        if (oc == SoapOutcome::Fault && (faultCode == 713 || faultCode == 714))
            return MappingQuery::NotFound; // end of table: no entry for our port
        if (oc != SoapOutcome::Ok) return MappingQuery::Unknown;
        std::string ext = XmlTag(body, "NewExternalPort");
        std::string proto = XmlTag(body, "NewProtocol");
        if (ext.empty() || proto.empty()) return MappingQuery::Unknown;
        if (atoi(ext.c_str()) != externalPort || proto != "TCP") continue;
        return ParseSpecificMappingEntry(body, clientOut, portOut, descOut,
                                         enabledOut)
                   ? MappingQuery::Found
                   : MappingQuery::Unknown;
    }
    return MappingQuery::Unknown; // cap reached: inconclusive
}

// Establish the port's state as firmly as the router
// allows (fix round): the specific query, one retry, then
// the generic scan. The old pre-check vetoed hosting on
// ANY inconclusive answer - a router faulting the query
// with 501 blocked a mapping AddPortMapping would have
// granted. Unknown still never authorises a deletion; the
// creation path treats it as "proceed, then verify".
static MappingQuery QueryWithFallback(const std::string& controlUrl,
                                      const std::string& serviceType,
                                      int externalPort,
                                      std::string& clientOut, int& portOut,
                                      std::string& descOut,
                                      bool* enabledOut = nullptr) {
    MappingQuery q = QuerySpecificMapping(controlUrl, serviceType,
                                          externalPort, clientOut, portOut,
                                          descOut, enabledOut);
    if (q != MappingQuery::Unknown) return q;
    q = QuerySpecificMapping(controlUrl, serviceType,
                             externalPort, clientOut, portOut,
                             descOut, enabledOut);
    if (q != MappingQuery::Unknown) return q;
    return ScanGenericMappings(controlUrl, serviceType, externalPort,
                               clientOut, portOut, descOut, enabledOut);
}

// Our ownership marker format: "Staunton-" + the 128-bit
// session ID as 32 hex characters. Anything else with the
// prefix is not provably ours (1A review).
static bool IsStauntonMarker(const std::string& desc) {
    if (desc.size() != 9 + 32) return false;
    if (desc.compare(0, 9, "Staunton-") != 0) return false;
    for (size_t i = 9; i < desc.size(); i++) {
        char c = desc[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

// One AddPortMapping request. Shared by creation, stale
// re-adoption and renewal so the argument shape lives once.
static SoapOutcome AddWithLease(const std::string& controlUrl,
                                const std::string& serviceType,
                                int externalPort, int internalPort,
                                const std::string& internalClient,
                                const std::string& marker, int lease,
                                int& faultOut) {
    char args[640];
    snprintf(args, sizeof args,
             "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort>"
             "<NewProtocol>TCP</NewProtocol><NewInternalPort>%d</NewInternalPort>"
             "<NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled>"
             "<NewPortMappingDescription>%s</NewPortMappingDescription>"
             "<NewLeaseDuration>%d</NewLeaseDuration>",
             externalPort, internalPort, internalClient.c_str(),
             marker.c_str(), lease);
    std::string body;
    faultOut = 0;
    return SoapCall(controlUrl, serviceType, "AddPortMapping", args, body,
                    faultOut);
}

static const int kLeaseSeconds = 3600;

// Ownership match against the recorded marker(s). Empty
// strings never match: a router response omitting the
// description must not "match" an empty altDescription
// (1A review round 3, blocker).
static bool MatchesRecordedDescription(const std::string& desc) {
    return (!gMapping.description.empty() &&
            desc == gMapping.description) ||
           (!gMapping.altDescription.empty() &&
            desc == gMapping.altDescription);
}

bool RemoveMapping();  // defined below; record resolution
                       // deletes through the same verification

const char* UpnpReasonName(UpnpFailReason r) {
    switch (r) {
        case UpnpFailReason::NoFailure: return "none";
        case UpnpFailReason::NoGateway: return "no-gateway";
        case UpnpFailReason::NoService: return "no-service";
        case UpnpFailReason::ServiceUnusable: return "service-unusable";
        case UpnpFailReason::ExternalIpUnavailable: return "external-ip-unavailable";
        case UpnpFailReason::SharedAddress: return "shared-address";
        case UpnpFailReason::PortOccupied: return "port-occupied";
        case UpnpFailReason::PortStateUnknown: return "port-state-unknown";
        case UpnpFailReason::MappingRefused: return "mapping-refused";
        case UpnpFailReason::MappingRefusedPermanentOnly: return "mapping-refused-permanent-only";
        case UpnpFailReason::MappingConflict: return "mapping-conflict";
        case UpnpFailReason::RecordUnresolved: return "record-unresolved";
    }
    return "unknown";
}

static void ClearMappingRecord() {
    gMapping.active = false;
    gMapping.pendingCleanup = false;
    gMapping.altDescription.clear();
    gMapping.connectionDeviceId.clear();
}

// Claim a verified stale Staunton entry as this session's
// record (description holds the stale marker until
// re-adoption lands; teardown can already delete it).
static void ClaimStaleRecord(const std::string& controlUrl,
                             const std::string& serviceType,
                             const std::string& connectionDeviceId, int port,
                             const std::string& local,
                             const std::string& staleDesc) {
    gMapping.active = true;
    gMapping.controlUrl = controlUrl;
    gMapping.serviceType = serviceType;
    gMapping.connectionDeviceId = connectionDeviceId;
    gMapping.externalPort = port;
    gMapping.internalClient = local;
    gMapping.internalPort = port;
    gMapping.description = staleDesc;
    gMapping.leaseSeconds = 0;
    gMapping.renewAtMs = 0;
    gMapping.pendingCleanup = false;
    gMapping.altDescription.clear();
}

// Record ownership PROVISIONALLY, before a creation
// request (Round 8 review): if the router applies the
// mapping but the response is lost, the record must
// already exist so teardown can resolve it - the record
// alone authorises no deletion; removal still verifies
// target and marker first.
static void ProvisionalRecord(const std::string& controlUrl,
                              const std::string& serviceType,
                              const std::string& connectionDeviceId, int port,
                              const std::string& local,
                              const std::string& marker) {
    gMapping.active = true;
    gMapping.controlUrl = controlUrl;
    gMapping.serviceType = serviceType;
    gMapping.connectionDeviceId = connectionDeviceId;
    gMapping.externalPort = port;
    gMapping.internalClient = local;
    gMapping.internalPort = port;
    gMapping.description = marker;
    gMapping.leaseSeconds = 0;
    gMapping.renewAtMs = 0;
    gMapping.pendingCleanup = false;
    gMapping.altDescription.clear();
}

static bool DeleteEntryAt(const std::string& controlUrl,
                          const std::string& serviceType, int port) {
    char args[256];
    snprintf(args, sizeof args,
             "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort>"
             "<NewProtocol>TCP</NewProtocol>", port);
    std::string body;
    return Soap(controlUrl, serviceType, "DeletePortMapping", args, body);
}

// Resolve an outstanding ownership record before any new
// record may be written (Rounds 7/9 invariant). ChatGPT
// delta round (BLOCKER 2) tightened WHERE resolution may
// be decided: the record's own endpoint is asked FIRST,
// and its answer decides. Only when that endpoint is
// transport-dead (the recorded control URL may be stale
// after a router address change) may the candidate's
// endpoint decide - and then only when the candidate is
// the recorded endpoint itself, or carries the same
// connectionDeviceId. Delta-2 round: that identity is
// the WANConnectionDevice UDN, because a mapping lives
// on its connection device's external interface - two
// connection devices under one root gateway hold
// different tables, so a sibling under the same root
// but a different connection device is foreign evidence
// exactly like another gateway. An empty identity on
// either side proves nothing. A foreign NotFound leaves
// the record preserved unresolved instead of cleared.
// An answered fault at the deciding endpoint leaves
// ownership unproven and refuses - the Round 10
// contract. Deletion still requires the entry to prove
// itself ours (target + marker); an entry that no
// longer matches was replaced, and nothing of ours
// remains to resolve.
static bool ResolveRecordAt(const std::string& controlUrl,
                            const std::string& serviceType,
                            const std::string& connectionDeviceId) {
    if (!gMapping.active) return true;
    const bool sameEndpoint = controlUrl == gMapping.controlUrl &&
                              serviceType == gMapping.serviceType;
    const bool sameTable = !connectionDeviceId.empty() &&
                           connectionDeviceId == gMapping.connectionDeviceId;
    std::string curClient, curDesc;
    int curPort = 0;
    SoapOutcome oc = SoapOutcome::Fail;
    int faultCode = 0;
    // The recorded endpoint decides whenever it answers.
    MappingQuery q = QuerySpecificMappingEx(gMapping.controlUrl,
                                            gMapping.serviceType,
                                            gMapping.externalPort,
                                            curClient, curPort, curDesc,
                                            nullptr, oc, faultCode);
    std::string decideUrl = gMapping.controlUrl;
    std::string decideSvc = gMapping.serviceType;
    if (q == MappingQuery::Unknown && oc == SoapOutcome::Fail) {
        // Transport-dead recorded endpoint: fall back to
        // retry+scan - at the recorded endpoint itself, or
        // at a same-table sibling endpoint (same
        // WANConnectionDevice). Any other endpoint's
        // answer is foreign evidence: refuse, preserving
        // the record.
        if (sameEndpoint) {
            q = QueryWithFallback(gMapping.controlUrl, gMapping.serviceType,
                                  gMapping.externalPort,
                                  curClient, curPort, curDesc);
        } else if (sameTable) {
            q = QueryWithFallback(controlUrl, serviceType,
                                  gMapping.externalPort,
                                  curClient, curPort, curDesc);
            decideUrl = controlUrl;
            decideSvc = serviceType;
        } else {
            return false; // unresolved: no endpoint entitled to decide
        }
    }
    if (q == MappingQuery::NotFound) {
        ClearMappingRecord(); // verified gone at an entitled endpoint
        return true;
    }
    if (q == MappingQuery::Unknown) return false; // unproven: refuse
    if (curClient != gMapping.internalClient ||
        curPort != gMapping.internalPort ||
        !MatchesRecordedDescription(curDesc)) {
        ClearMappingRecord(); // replaced: not ours, never touched
        return true;
    }
    if (!DeleteEntryAt(decideUrl, decideSvc, gMapping.externalPort))
        return false; // record retained for the cleanup retry
    ClearMappingRecord();
    return true;
}

// Re-adopt a stale Staunton entry under this session's
// marker with a fresh finite lease (1A review): the stale
// entry's remaining lease is unknown and could lapse
// mid-session, and a disabled stale entry must be
// re-enabled. Safe because HostBegin binds the listener
// before mapping: holding the port proves no live
// Staunton host owns this entry. The record is claimed
// first, so teardown can delete the entry whatever the
// re-adoption's outcome. Fix round: a 718 here (some
// firmware refuses to treat Add as overwrite-renew for an
// entry it still holds) no longer fails the attempt - the
// entry is re-queried, and if it is still the enabled
// stale entry forwarding to us, it is adopted under its
// existing marker with prompt re-verification scheduled
// (renewal re-adopts under the session marker at once).
static bool AdoptStaleEntry(const std::string& controlUrl,
                            const std::string& serviceType,
                            const std::string& connectionDeviceId, int port,
                            const std::string& local,
                            const std::string& staleDesc,
                            const std::string& marker, bool& ownedOut,
                            UpnpFailReason& reason, int& faultOut) {
    ClaimStaleRecord(controlUrl, serviceType, connectionDeviceId, port, local, staleDesc);
    int faultCode = 0;
    SoapOutcome oc = AddWithLease(controlUrl, serviceType, port, port,
                                  local, marker, kLeaseSeconds, faultCode);
    if (oc == SoapOutcome::Ok) {
        gMapping.description = marker;
        gMapping.altDescription.clear();
        gMapping.leaseSeconds = kLeaseSeconds;
        gMapping.renewAtMs = 0;
        ownedOut = true;
        return true;
    }
    if (oc == SoapOutcome::Fail) {
        // Ambiguous lost response: either marker may be on
        // the router; both are recorded and renewal resolves
        // promptly (1A review rounds 2-3).
        gMapping.altDescription = marker;
        gMapping.leaseSeconds = kLeaseSeconds;
        gMapping.renewAtMs = 1;
        reason = UpnpFailReason::PortStateUnknown;
        return false;
    }
    faultOut = faultCode;
    if (faultCode == 725) {
        // Keep the claim (teardown still deletes the stale
        // entry) but never re-create it as a permanent
        // forward under the new marker (owner policy).
        reason = UpnpFailReason::MappingRefusedPermanentOnly;
        return false;
    }
    if (faultCode == 718) {
        std::string curClient, curDesc;
        int curPort = 0;
        bool curEnabled = false;
        MappingQuery q = QueryWithFallback(controlUrl, serviceType, port,
                                           curClient, curPort, curDesc,
                                           &curEnabled);
        if (q == MappingQuery::Found && curClient == local &&
            curPort == port && curDesc == staleDesc && curEnabled) {
            // Still the stale entry, forwarding to us: adopt
            // under its marker; renewal (due at once) moves
            // it to the session marker with a fresh lease.
            gMapping.altDescription = marker;
            gMapping.leaseSeconds = kLeaseSeconds;
            gMapping.renewAtMs = 1;
            ownedOut = true;
            return true;
        }
        if (q == MappingQuery::Found &&
            (curClient != local || curPort != port)) {
            ClearMappingRecord(); // replaced under us: not ours
            reason = UpnpFailReason::PortOccupied;
            return false;
        }
        if (q == MappingQuery::Found) {
            ClearMappingRecord(); // changed/disabled: not provably ours
            reason = UpnpFailReason::MappingConflict;
            return false;
        }
        if (q == MappingQuery::NotFound) {
            ClearMappingRecord(); // vanished: nothing to adopt
            reason = UpnpFailReason::MappingConflict;
            return false;
        }
        reason = UpnpFailReason::PortStateUnknown; // claim stands for teardown
        return false;
    }
    reason = UpnpFailReason::MappingRefused;
    return false;
}

// Create the mapping in a slot the pre-check proved free,
// or whose state could not be established (verifyAfter:
// the Add's success must be confirmed by a query before
// the mapping counts as usable - an unestablished slot
// may have held a foreign entry the Add quietly replaced
// or ignored, and only the router's own answer settles
// which). Fault 718 is never the end of the story: the
// entry is re-queried and judged - ours, usable-unclaimed,
// occupied, or conflict.
static bool CreateFreshMapping(const std::string& controlUrl,
                               const std::string& serviceType,
                               const std::string& connectionDeviceId, int port,
                               const std::string& local,
                               const std::string& marker, bool verifyAfter,
                               bool& ownedOut,
                               UpnpFailReason& reason, int& faultOut) {
    ProvisionalRecord(controlUrl, serviceType, connectionDeviceId, port, local, marker);
    int faultCode = 0;
    SoapOutcome oc = AddWithLease(controlUrl, serviceType, port, port,
                                  local, marker, kLeaseSeconds, faultCode);
    if (oc == SoapOutcome::Fail) {
        // Ambiguous: the mapping may exist with our marker.
        // Keep the provisional record for teardown/renewal
        // to resolve; report no usable mapping.
        gMapping.leaseSeconds = kLeaseSeconds;
        gMapping.renewAtMs = 0;
        reason = UpnpFailReason::PortStateUnknown;
        return false;
    }
    if (oc == SoapOutcome::Ok) {
        if (!verifyAfter) {
            gMapping.leaseSeconds = kLeaseSeconds;
            gMapping.renewAtMs = 0; // set on the first poll tick
            ownedOut = true;
            return true;
        }
        std::string curClient, curDesc;
        int curPort = 0;
        bool curEnabled = false;
        MappingQuery q = QueryWithFallback(controlUrl, serviceType, port,
                                           curClient, curPort, curDesc,
                                           &curEnabled);
        if (q == MappingQuery::Found && curClient == local &&
            curPort == port && curDesc == marker && curEnabled) {
            gMapping.leaseSeconds = kLeaseSeconds;
            gMapping.renewAtMs = 0;
            ownedOut = true;
            return true;
        }
        if (q == MappingQuery::Found && curClient == local &&
            curPort == port && !IsStauntonMarker(curDesc)) {
            // A foreign entry forwards to us; our Add did
            // not replace it. Usable while enabled, never
            // claimed (the pre-check would have said so had
            // it been able to answer).
            ClearMappingRecord();
            if (curEnabled) { ownedOut = false; return true; }
            reason = UpnpFailReason::PortOccupied;
            return false;
        }
        if (q == MappingQuery::Found && curClient == local &&
            curPort == port && IsStauntonMarker(curDesc)) {
            // A stale Staunton entry the pre-check could not
            // see: adopt it properly.
            ClearMappingRecord();
            return AdoptStaleEntry(controlUrl, serviceType, connectionDeviceId, port, local,
                                   curDesc, marker, ownedOut, reason,
                                   faultOut);
        }
        if (q == MappingQuery::Found) {
            ClearMappingRecord();
            reason = UpnpFailReason::PortOccupied;
            return false;
        }
        if (q == MappingQuery::NotFound) {
            // Add claimed success, nothing is there: the
            // router's answers contradict each other - fail
            // safe, claim nothing.
            ClearMappingRecord();
            reason = UpnpFailReason::PortStateUnknown;
            return false;
        }
        // Unverifiable: the record stands (renewal resolves
        // promptly), but the mapping is not reported usable.
        gMapping.leaseSeconds = kLeaseSeconds;
        gMapping.renewAtMs = 1;
        reason = UpnpFailReason::PortStateUnknown;
        return false;
    }
    // Fault: the router explicitly refused this Add.
    faultOut = faultCode;
    if (faultCode == 725) {
        // Permanent leases only (owner policy, 10 Dec 2026):
        // Staunton never creates a permanent automatic
        // forward - the player forwards by hand instead.
        ClearMappingRecord();
        reason = UpnpFailReason::MappingRefusedPermanentOnly;
        return false;
    }
    if (faultCode == 718) {
        std::string curClient, curDesc;
        int curPort = 0;
        bool curEnabled = false;
        MappingQuery q = QueryWithFallback(controlUrl, serviceType, port,
                                           curClient, curPort, curDesc,
                                           &curEnabled);
        if (q == MappingQuery::Found && curClient == local &&
            curPort == port && curDesc == marker) {
            // Our entry stands despite the fault (applied,
            // then misreported): owned, usable while enabled.
            if (curEnabled) {
                gMapping.leaseSeconds = kLeaseSeconds;
                gMapping.renewAtMs = 0;
                ownedOut = true;
                return true;
            }
            reason = UpnpFailReason::PortStateUnknown; // record stands
            return false;
        }
        if (q == MappingQuery::Found && curClient == local &&
            curPort == port && IsStauntonMarker(curDesc)) {
            ClearMappingRecord();
            return AdoptStaleEntry(controlUrl, serviceType, connectionDeviceId, port, local,
                                   curDesc, marker, ownedOut, reason,
                                   faultOut);
        }
        if (q == MappingQuery::Found && curClient == local &&
            curPort == port) {
            ClearMappingRecord(); // foreign, forwarding to us
            if (curEnabled) { ownedOut = false; return true; }
            reason = UpnpFailReason::PortOccupied;
            return false;
        }
        if (q == MappingQuery::Found) {
            ClearMappingRecord();
            reason = UpnpFailReason::PortOccupied;
            return false;
        }
        if (q == MappingQuery::NotFound) {
            ClearMappingRecord();
            reason = UpnpFailReason::MappingConflict;
            return false;
        }
        reason = UpnpFailReason::PortStateUnknown; // provisional stands
        return false;
    }
    ClearMappingRecord();
    reason = UpnpFailReason::MappingRefused;
    return false;
}

// The creation core, against an already-discovered control
// URL (exposed for the suite's fake-router regression test).
bool AddMappingAtEx(const std::string& controlUrl, const std::string& serviceType,
                    const std::string& connectionDeviceId,
                    int port, bool& ownedOut, const std::string& marker,
                    UpnpFailReason& reason, int& faultOut) {
    ownedOut = false;
    reason = UpnpFailReason::NoFailure;
    faultOut = 0;
    // The invariant is enforced HERE, at the record-writing
    // boundary (Round 9 review): this core is the record's
    // only writer besides RemoveMapping, and it refuses to
    // overwrite an unresolved record no matter who calls it -
    // production path or test seam alike.
    if (gMapping.active && !ResolveRecordAt(controlUrl, serviceType, connectionDeviceId)) {
        reason = UpnpFailReason::RecordUnresolved;
        return false;
    }
    std::string local = LocalIp();
    std::string curClient, curDesc;
    int curPort = 0;
    bool curEnabled = false;
    MappingQuery q = QueryWithFallback(controlUrl, serviceType, port,
                                       curClient, curPort, curDesc,
                                       &curEnabled);
    if (q == MappingQuery::Found) {
        if (curClient != local || curPort != port) {
            reason = UpnpFailReason::PortOccupied;
            return false;  // someone else's entry: never claim it
        }
        if (!IsStauntonMarker(curDesc)) {
            // A foreign entry forwarding to us: used while it
            // is enabled, never claimed; a disabled one
            // forwards nothing and is not a usable mapping.
            if (curEnabled) return true;
            reason = UpnpFailReason::PortOccupied;
            return false;
        }
        // Ours: a stale entry from a crashed or window-closed
        // earlier session (Batch 1A, M2).
        return AdoptStaleEntry(controlUrl, serviceType, connectionDeviceId, port, local,
                               curDesc, marker, ownedOut, reason, faultOut);
    }
    if (q == MappingQuery::NotFound)
        return CreateFreshMapping(controlUrl, serviceType, connectionDeviceId, port, local,
                                  marker, false, ownedOut, reason, faultOut);
    // Unknown: the router would not establish the port's
    // state. The old code vetoed hosting here; the fix
    // round proceeds to Add and lets its verified result
    // decide (CreateFreshMapping with verifyAfter).
    return CreateFreshMapping(controlUrl, serviceType, connectionDeviceId, port, local,
                              marker, true, ownedOut, reason, faultOut);
}

bool AddMappingAt(const std::string& controlUrl, const std::string& serviceType,
                  int port, bool& ownedOut, const std::string& marker) {
    UpnpFailReason reason;
    int fault = 0;
    return AddMappingAtEx(controlUrl, serviceType, "", port, ownedOut, marker,
                          reason, fault);
}

// Ensures a forwarding for (port -> this machine) exists.
// ownedOut is set only when THIS call created (or adopted)
// the entry and recorded it for later verified deletion; a
// pre-existing entry that already forwards to us is used
// but never claimed, and an entry owned by another client
// is never overwritten. Discovery yields every WAN service
// candidate; each is probed (GetExternalIPAddress must
// yield a usable address) and tried in turn, so an inert
// WANIPConnection on a PPPoE gateway costs one probe, not
// the attempt. The reported reason is the last candidate
// that reached the Add stage, else the probe failure.
//
// ChatGPT delta round (BLOCKER 2): iteration STOPS the
// moment a candidate attempt fails with an ownership
// record still active. That record is an ambiguous
// creation - the candidate's router may have applied the
// mapping while its answer was lost - and it may only be
// settled against its own endpoint (or a same-table
// sibling: same WANConnectionDevice, delta-2 round). Trying the next candidate would resolve the
// record against foreign evidence and could clear it
// while the mapping it tracks still exists, untracked.
// The record is preserved; teardown/renewal verified
// cleanup settles it against its recorded endpoint.
bool AddMappingCandidatesEx(const std::vector<UpnpCandidate>& candidates,
                            int port, std::string& externalIp,
                            bool& ownedOut, const std::string& marker,
                            UpnpFailReason& reason, int& faultOut) {
    ownedOut = false;
    reason = UpnpFailReason::NoFailure;
    faultOut = 0;
    externalIp.clear();
    bool anyAddStage = false;
    UpnpFailReason addReason = UpnpFailReason::NoFailure;
    int addFault = 0;
    bool anyExtIpFailure = false;
    for (const UpnpCandidate& cand : candidates) {
        std::string body;
        int probeFault = 0;
        SoapOutcome oc = SoapCall(cand.controlUrl, cand.serviceType,
                                  "GetExternalIPAddress", "", body,
                                  probeFault);
        std::string ext;
        if (oc == SoapOutcome::Ok) {
            ext = XmlTag(body, "NewExternalIPAddress");
            unsigned octets[4];
            if (!ParseIpv4Strict(ext, octets) || ext == "0.0.0.0") {
                anyExtIpFailure = true;
                continue; // answered, but no usable public address
            }
        } else if (oc == SoapOutcome::Fault && probeFault != 401) {
            anyExtIpFailure = true;
            continue;
        } else {
            continue; // 401 (action unsupported) or silence: inert candidate
        }
        if (cand.controlUrlUnresolved) {
            // Delta-5 round: the controlURL as written
            // carried a reference this parser cannot
            // resolve, so the endpoint just probed may
            // not be the endpoint the description meant.
            // The probe above is read-only; the mapping
            // stage - the only path that records
            // ownership - is never entered for such a
            // candidate, however the probe answered.
            continue;
        }
        bool owned = false;
        UpnpFailReason candReason = UpnpFailReason::NoFailure;
        int candFault = 0;
        if (AddMappingAtEx(cand.controlUrl, cand.serviceType, cand.connectionDeviceId,
                           port, owned, marker, candReason, candFault)) {
            externalIp = ext;
            ownedOut = owned;
            return true;
        }
        anyAddStage = true;
        addReason = candReason;
        addFault = candFault;
        if (gMapping.active) {
            // Unresolved record: stop. No further candidate
            // is probed, no replacement Add is attempted.
            reason = UpnpFailReason::RecordUnresolved;
            faultOut = addFault;
            return false;
        }
    }
    if (anyAddStage) {
        reason = addReason;
        faultOut = addFault;
    } else {
        reason = anyExtIpFailure ? UpnpFailReason::ExternalIpUnavailable
                                 : UpnpFailReason::ServiceUnusable;
    }
    return false;
}

bool AddMappingEx(int port, std::string& externalIp, bool& ownedOut,
                  const std::string& marker,
                  UpnpFailReason& reason, int& faultOut) {
    ownedOut = false;
    reason = UpnpFailReason::NoFailure;
    faultOut = 0;
    externalIp.clear();
    std::vector<UpnpCandidate> candidates;
    UpnpFailReason discReason = UpnpFailReason::NoGateway;
    if (!DiscoverCandidates(candidates, discReason)) {
        reason = discReason;
        return false;
    }
    return AddMappingCandidatesEx(candidates, port, externalIp, ownedOut,
                                  marker, reason, faultOut);
}

bool AddMapping(int port, std::string& externalIp, bool& ownedOut,
                const std::string& marker) {
    UpnpFailReason reason;
    int fault = 0;
    return AddMappingEx(port, externalIp, ownedOut, marker, reason, fault);
}

bool MappingRecordActive() { return gMapping.active; }

// Teardown could not confirm removal: the record becomes
// pending cleanup - retried for removal, never renewed.
bool ConsumeMappingLost() {
    bool f = gMapping.lostFlag;
    gMapping.lostFlag = false;
    if (f) gMapping.lostReported = true;
    return f;
}

bool ConsumeMappingRestored() {
    bool f = gMapping.restoredFlag;
    gMapping.restoredFlag = false;
    return f;
}

void MarkPendingCleanup() {
    if (!gMapping.active) return;
    gMapping.pendingCleanup = true;
    gMapping.nextRetryMs = 0;      // scheduled on the next poll
    gMapping.retryBackoffMs = 30000;
}

// Deletes the mapping this session created - and only that
// one. Deletion is attempted only when the verification query
// PROVES the current entry is still ours (target and marker
// match). Unknown query state means no deletion at all and
// the record is retained for a later retry; NotFound clears
// the record (nothing remains); a verified entry that no
// longer matches is not ours and is never touched.
// Accuracy note: the verification is BEST-EFFORT, not atomic.
// UPnP offers no conditional delete - DeletePortMapping is
// keyed by external port and protocol alone - so an entry
// replaced by another router client in the window between
// the verification query and the delete request could still
// be removed by that delete. The marker check narrows the
// exposure to that race window; UPnP cannot close it.
bool RemoveMapping() {
    if (!gMapping.active) return true;
    std::string curClient, curDesc;
    int curPort = 0;
    MappingQuery q = QuerySpecificMapping(gMapping.controlUrl,
                                          gMapping.serviceType,
                                          gMapping.externalPort,
                                          curClient, curPort, curDesc);
    if (q == MappingQuery::NotFound) {
        ClearMappingRecord();  // the entry is already gone
        return true;
    }
    if (q == MappingQuery::Unknown)
        return false;  // ownership not established: do not
                       // delete; record retained for retry
    if (curClient != gMapping.internalClient ||
        curPort != gMapping.internalPort ||
        !MatchesRecordedDescription(curDesc)) {
        // The entry at our external port is not provably the
        // one we created (replaced, or the router does not
        // return our marker): never delete it.
        ClearMappingRecord();
        return true;
    }
    char args[256];
    snprintf(args, sizeof args,
             "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort>"
             "<NewProtocol>TCP</NewProtocol>", gMapping.externalPort);
    std::string body;
    if (!Soap(gMapping.controlUrl, gMapping.serviceType,
              "DeletePortMapping", args, body))
        return false;  // record retained: retried at shutdown
                       // and at the next session teardown
    ClearMappingRecord();
    return true;
}

// Renews a finite-lease mapping before it lapses (Batch 1A,
// fix round). Three gates, in order:
//  1. Entitlement: only an active host session holding its
//     listener may renew. A pending-cleanup record (teardown
//     removal failed) is NEVER renewed - that would defeat
//     the finite lease it exists to fall back on.
//  2. Ownership: the entry is re-queried and must still be
//     ours (client, port, marker, enabled) before any
//     AddPortMapping, because Add can overwrite a same-client
//     entry another application has since changed. The
//     query-to-renew race remains, as with deletion; UPnP
//     offers no conditional operation. Best-effort, stated.
//  3. Schedule: half-life renewal, one-minute retry on
//     transient failure; the hour-long lease absorbs both.
// Blocking budget, stated accurately: each SOAP stage
// (connect, send, receive) is bounded at 2 s and the timeout
// options are verified, but query+renew is two SOAP calls,
// so a black-hole router can stall one poll by up to ~12 s
// in the pathological case (once per half-life or retry).
// A single monotonic deadline or async renewal is the known
// refinement; not required for 1A.
void RenewMappingIfDue(uint64_t nowMs, bool entitled) {
    if (!gMapping.active || gMapping.leaseSeconds <= 0) return;
    if (!entitled || gMapping.pendingCleanup) return;
    if (gMapping.renewAtMs == 0) {
        // First poll tick after creation: schedule from here.
        gMapping.renewAtMs = nowMs + uint64_t(gMapping.leaseSeconds) * 500;
        return;
    }
    if (nowMs < gMapping.renewAtMs) return;
    std::string curClient, curDesc;
    int curPort = 0;
    bool curEnabled = false;
    MappingQuery q = QuerySpecificMapping(gMapping.controlUrl,
                                          gMapping.serviceType,
                                          gMapping.externalPort,
                                          curClient, curPort, curDesc,
                                          &curEnabled);
    if (q == MappingQuery::Unknown) {
        gMapping.renewAtMs = nowMs + 60000;  // do not add blind
        return;
    }
    if (q == MappingQuery::Found &&
        (curClient != gMapping.internalClient ||
         curPort != gMapping.internalPort ||
         !MatchesRecordedDescription(curDesc) || !curEnabled)) {
        // Replaced or disabled under us: not ours to overwrite
        // or renew. Drop the record; hosting continues and
        // the status surface owns telling the player.
        fprintf(stderr, "[online] UPnP mapping changed or disabled; "
                        "renewal refused\n");
        gMapping.active = false;
        gMapping.lostFlag = true;  // surfaced to the host UI
        return;
    }
    // Ambiguous re-adoption resolution: whichever marker the
    // router actually holds becomes the recorded identity;
    // if the old one remained, the renewal below re-adopts
    // under this session's marker immediately.
    // Invariant: once re-adoption has begun, every successful
    // recovery ends under THIS session's marker - old marker
    // found, new marker found, or entry gone entirely
    // (NotFound recreates under the new marker, never the
    // stale one).
    std::string renewMarker = gMapping.altDescription.empty()
                                  ? gMapping.description
                                  : gMapping.altDescription;
    // Found-and-ours renews; NotFound (lapsed) recreates -
    // both are the same AddPortMapping while entitled.
    int faultCode = 0;
    SoapOutcome oc = AddWithLease(gMapping.controlUrl, gMapping.serviceType,
                                  gMapping.externalPort,
                                  gMapping.internalPort,
                                  gMapping.internalClient,
                                  renewMarker,
                                  gMapping.leaseSeconds, faultCode);
    if (oc == SoapOutcome::Ok) {
        if (gMapping.lostReported) {
            // Forwarding verified again after a reported loss:
            // the warning describes current state, so it clears.
            gMapping.lostReported = false;
            gMapping.restoredFlag = true;
        }
        gMapping.description = renewMarker;
        gMapping.altDescription.clear();
        gMapping.renewAtMs = nowMs + uint64_t(gMapping.leaseSeconds) * 500;
    } else if (oc == SoapOutcome::Fault && faultCode == 718) {
        // Fix round: some firmware refuses Add-as-renew for
        // an entry it still holds (718). That is not a loss
        // if the entry is still ours and enabled - verify,
        // and re-verify on a shorter cadence (the lease
        // cannot be extended by Add on such firmware, so
        // the entry's remaining life is watched instead).
        std::string vClient, vDesc;
        int vPort = 0;
        bool vEnabled = false;
        MappingQuery vq = QuerySpecificMapping(gMapping.controlUrl,
                                               gMapping.serviceType,
                                               gMapping.externalPort,
                                               vClient, vPort, vDesc,
                                               &vEnabled);
        if (vq == MappingQuery::Found &&
            vClient == gMapping.internalClient &&
            vPort == gMapping.internalPort &&
            MatchesRecordedDescription(vDesc) && vEnabled) {
            if (gMapping.lostReported) {
                gMapping.lostReported = false;
                gMapping.restoredFlag = true;
            }
            gMapping.description = vDesc;
            gMapping.altDescription.clear();
            gMapping.renewAtMs = nowMs + 600000; // re-verify in 10 min
        } else if (vq == MappingQuery::Found) {
            // Replaced or disabled under us (the query gate's
            // verdict, reached one step later).
            fprintf(stderr, "[online] UPnP mapping changed or disabled; "
                            "renewal refused\n");
            gMapping.active = false;
            gMapping.lostFlag = true;
        } else {
            if (q == MappingQuery::NotFound || vq == MappingQuery::NotFound)
                gMapping.lostFlag = true;
            gMapping.renewAtMs = nowMs + 60000;
        }
    } else {
        // Confirmed absent (NotFound) and re-creation failed:
        // forwarding is lost, say so now (round 3).
        if (q == MappingQuery::NotFound) gMapping.lostFlag = true;
        gMapping.renewAtMs = nowMs + 60000;  // retry in a minute
    }
}

// Pending-cleanup removal retry (Batch 1A fix round): while
// the application runs with no session, a mapping whose
// teardown removal failed is retried with bounded backoff
// instead of waiting for the next session or process exit.
void RetryPendingRemoval(uint64_t nowMs) {
    if (!gMapping.active || !gMapping.pendingCleanup) return;
    if (gMapping.nextRetryMs == 0) {
        gMapping.nextRetryMs = nowMs + gMapping.retryBackoffMs;
        return;
    }
    if (nowMs < gMapping.nextRetryMs) return;
    if (RemoveMapping()) return;  // record cleared inside
    uint64_t doubled = gMapping.retryBackoffMs * 2;
    gMapping.retryBackoffMs = doubled < 300000 ? doubled : 300000;
    gMapping.nextRetryMs = nowMs + gMapping.retryBackoffMs;
}

bool ParseIpv4Strict(const std::string& ip, unsigned octets[4]) {
    // Exactly four decimal octets, each 0-255, no leading
    // sign, no trailing characters (Round 7 review: sscanf
    // accepted trailing junk and out-of-range octets).
    size_t pos = 0;
    for (int i = 0; i < 4; i++) {
        if (pos >= ip.size() || ip[pos] < '0' || ip[pos] > '9') return false;
        unsigned v = 0;
        int digits = 0;
        while (pos < ip.size() && ip[pos] >= '0' && ip[pos] <= '9') {
            v = v * 10 + unsigned(ip[pos] - '0');
            if (++digits > 3 || v > 255) return false;
            pos++;
        }
        octets[i] = v;
        if (i < 3) {
            if (pos >= ip.size() || ip[pos] != '.') return false;
            pos++;
        }
    }
    return pos == ip.size();
}

bool IpIsPrivateOrShared(const std::string& ip) {
    // Despite the name this is the "not globally routable"
    // test (Round 6 review): the IANA special-purpose ranges
    // are excluded positively, so link-local, documentation,
    // benchmarking, multicast and reserved space are never
    // mistaken for a public address. Input that is not a
    // strict dotted quad is not globally routable either.
    unsigned o[4];
    if (!ParseIpv4Strict(ip, o)) return true;
    unsigned a = o[0], b = o[1], c = o[2], d = o[3];
    if (a == 0) return true;                             // 0.0.0.0/8 this-host
    if (a == 10 || a == 127) return true;                // private / loopback
    if (a == 100 && b >= 64 && b <= 127) return true;    // CGNAT shared space
    if (a == 169 && b == 254) return true;               // link-local
    if (a == 172 && b >= 16 && b <= 31) return true;     // private
    if (a == 192 && b == 0 && c == 0) {
        // 192.0.0.0/24 special registry - except .9 and .10,
        // which IANA lists as globally reachable.
        if (d == 9 || d == 10) return false;
        return true;
    }
    if (a == 192 && b == 0 && c == 2) return true;       // TEST-NET-1
    if (a == 192 && b == 88 && c == 99) return true;     // 6to4 relay anycast (deprecated)
    if (a == 192 && b == 168) return true;               // private
    if (a == 198 && (b == 18 || b == 19)) return true;   // benchmarking 198.18.0.0/15
    if (a == 198 && b == 51 && c == 100) return true;    // TEST-NET-2
    if (a == 203 && b == 0 && c == 113) return true;     // TEST-NET-3
    if (a >= 224) return true;                           // multicast / reserved / broadcast
    return false;
}

} // namespace upnp

// ------------------------------------------------------------------
// Manager state
static uint8_t gSecret[32] = {};
static uint8_t gSid[16] = {};
static OnlineSock gListener = OnlineInvalidSock();
static OnlineSession* gPeer = nullptr;
static OnlineChannel* gPeerChan = nullptr;
static bool gNetReady = false;
static bool gUpnpEnabled = true;
static bool gEndSent = false;
static uint32_t gPingCorr = 0;
static uint64_t gLastPingMs = 0;
// Menu-state sync edge tracker (pause-clocks rule): the last
// local menu state successfully queued to THIS peer generation.
// Invalidated whenever the generation changes, so the current
// state is re-sent after START and after every reconnect SYNC
// (the peer's copy of our state does not survive a reconnect,
// and neither does ours of theirs - peerInMenu resets with it).
static bool gMenuSentValid = false;
static bool gMenuSentState = false;
static std::string gJoinIp;
static int gJoinPort = 0;
static std::string gJoinName;
static uint32_t gRejoinPly = 0xFFFFFFFFu;

struct Pending {
    OnlineSock sock;
    OnlineSession* sess;
    OnlineChannel* chan;
    uint64_t acceptedMs;
    uint32_t ip;
    uint64_t gen;  // this connection's identity, stamped at
                   // accept time (1C): its events route to this
                   // record until promotion makes it current
    bool classified = false;  // join diagnostics: host attempt
                              // outcome recorded exactly once
};

// ---- Batch 1C peer-generation state ----
// Every connection (pending or promoted, host or joiner) owns
// a generation token assigned when the connection is created.
// Events are handled only when stamped with the CURRENT peer
// generation (or routed through their pending record before
// promotion); a queued event from a replaced generation is
// discarded, never re-stamped at dequeue time.
static uint64_t gNextGen = 1;
static uint64_t gPeerGen = 0;      // generation of gPeer (0 = none)
static uint64_t gDesyncGen = 0;    // generation the desync latch poisons
static uint64_t gNowMs = 0;        // last OnlinePoll clock
static uint64_t gAttemptStartMs = 0;  // joiner connect/reconnect start
static uint64_t gSyncDeadlineMs = 0;  // SYNC cycle deadline (0 = none)
static uint64_t gPeerSinceMs = 0;  // when gPeer authenticated
// Batch 1D preference snapshot (audit M5): tcIndex/aiEnabled
// as they were before the session took ownership, restored
// exactly once by teardown (or immediately on a failed Begin).
// boardFromOnline is the AI safeguard's board-ownership flag:
// restoring aiEnabled restores a PREFERENCE for the next local
// game, never permission to move on the online board.
bool boardFromOnline = false;
static bool gPrefHeld = false;
static int gSavedTcIndex = 0;
static bool gSavedAiEnabled = false;
static void CapturePreferences() {
    if (gPrefHeld) return;  // never stacks (cross-role Begin
                            // tears down + restores first)
    gSavedTcIndex = tcIndex;
    gSavedAiEnabled = aiEnabled;
    gPrefHeld = true;
}
static void RestorePreferences() {
    if (!gPrefHeld) return;  // no snapshot: touch nothing -
                             // never overwrite with defaults
    tcIndex = gSavedTcIndex;
    aiEnabled = gSavedAiEnabled;
    aiPending = false;
    aiAfterAnim = false;
    gPrefHeld = false;
    // boardFromOnline deliberately NOT cleared: the displayed
    // board is still the online one until a local StartGame.
}
static const uint64_t kHandshakeTimeoutMs = 10000;
static const uint64_t kSyncTimeoutMs = 10000;
static const uint64_t kStalePeerMs = 10000;  // missed-PONG threshold
static const uint64_t kPingCadenceMs = 2000;
static std::vector<Pending> gPending;
struct Attempt { uint32_t ip; uint64_t ms; };
static std::vector<Attempt> gAttempts;

static void DestroyPeer() {
    if (gPeerChan) { OnlineCloseSock(gPeerChan->sock); delete gPeerChan; gPeerChan = nullptr; }
    if (gPeer) { delete gPeer; gPeer = nullptr; }
    gPeerGen = 0;
    gSyncDeadlineMs = 0;
    gOnline.peerInMenu = false;
    gMenuSentValid = false;
}

// Enter/refresh PeerGone: clocks and input freeze (peerGone),
// the session and secret survive, Reconnect/Leave are the
// exits. peerGoneSinceMs is set once per outage (HUD elapsed).
static void EnterPeerGone(OnlineStatus st, uint64_t nowMs,
                          OnlinePeerState ps = OnlinePeerState::Gone) {
    gOnline.peerGone = true;
    gOnline.sessionLive = false;
    gOnline.peerInMenu = false;  // stale report dies with the
    gMenuSentValid = false;      // connection; re-synced on return
    gOnline.reconnecting = false;
    gOnline.peerState = ps;
    if (gOnline.peerGoneSinceMs == 0) gOnline.peerGoneSinceMs = nowMs ? nowMs : 1;
    // Terminal and connection state are orthogonal (1D): a
    // finished game that loses its peer is Finished+Gone,
    // never demoted to a live PeerGone.
    if (gOnline.phase != OnlinePhase::Finished)
        gOnline.phase = OnlinePhase::PeerGone;
    gOnline.status = st;
    glutPostRedisplay();
}

// Central terminal funnel (Batch 1D): every ending route -
// local/peer resignation, both draw-acceptance directions,
// board-derived endings, flag fall, terminal SYNC, host
// resignation while disconnected - lands here. Idempotent,
// session-owned only, preserves the authoritative result.
// proposalPending is deliberately NOT touched: it clears only
// on authoritative resolution or teardown (1C rule), never
// merely because the game became terminal.
static void NoteOnlineTerminal() {
    if (gOnline.role == OnlineRole::Off) return;
    if (gOnline.phase != OnlinePhase::InGame &&
        gOnline.phase != OnlinePhase::PeerGone &&
        gOnline.phase != OnlinePhase::Finished) return;
    gOnline.phase = OnlinePhase::Finished;
    drawOfferPending = false;
    resignArmed = false;
    if (gOnline.peerState == OnlinePeerState::Live) {
        gOnline.peerGone = false;
        gOnline.peerGoneSinceMs = 0;
        gOnline.status = OnlineStatus::GameFinished;
    }
    // Gone/Syncing/Failed keep their honest status (PeerGone,
    // HostEnded, PeerLeft, Syncing, Desync...): Finished says
    // the game ended, the status says where the peer is.
    glutPostRedisplay();
}

// A generation authenticated: the previous generation's desync
// latch dies with it (desync poisons the connection, not the
// session). proposalPending deliberately does NOT clear here -
// it is session-level and clears only after SYNC + ACK (1C).
static void NoteGenerationAuthenticated(uint64_t nowMs) {
    gOnline.desynced = false;
    gDesyncGen = 0;
    gOnline.peerInMenu = false;
    gMenuSentValid = false;
    gPeerSinceMs = nowMs;
    gLastPingMs = nowMs;
}
static void DestroyPending(Pending& p) {
    OnlineCloseSock(p.sock);
    delete p.chan;
    delete p.sess;
}
static void SetPhase(OnlinePhase ph, OnlineStatus st) {
    gOnline.phase = ph;
    gOnline.status = st;
    glutPostRedisplay();
}

// ------------------------------------------------------------------
// Join diagnostics (brief rev6): classification mappings, host
// attempt recording, and the asynchronous TCP connect machine.
//
// The manager classifies from provenance (stage + origin +
// proofSentAtClose snapshot), never from byeReason alone: a
// peer-supplied reason byte cannot establish proof rejection,
// slot rejection, or a version difference (brief 4.2.2/4.4.4.1).
OnlineStatus OnlineJoinerDiagStatus(const OnlineEvent& e) {
    using S = OnlineStatus;
    if (e.kind == OnlineEventKind::AuthFailed) {
        switch (e.diagOrigin) {
            case OnlineDiagOrigin::VersionMismatch:
                return S::VersionMismatch;
            case OnlineDiagOrigin::LocalCrypto:
            case OnlineDiagOrigin::LocalInput:
                return S::LocalSignInError;
            case OnlineDiagOrigin::HostProofRejected:
                return S::HostProofInvalid;
            case OnlineDiagOrigin::ProofRejected:
                return S::ProofRefused;
            default:
                return S::AuthFailed;  // deprecated fallback
        }
    }
    if (e.kind == OnlineEventKind::Closed) {
        if (e.diagOrigin == OnlineDiagOrigin::InvalidData) {
            // Invalid data before a valid CHALLENGE is an
            // invalid greeting; after one (AwaitFinish) or as a
            // malformed FINISH (FinishVerify) it is invalid
            // handshake data - never HostProofInvalid (no proof
            // comparison happened) and never HelloStalled.
            if (e.diagStage == OnlineDiagStage::AwaitFinish ||
                e.diagStage == OnlineDiagStage::FinishVerify)
                return S::InvalidHandshakeData;
            return S::InvalidGreeting;
        }
        if (e.diagOrigin == OnlineDiagOrigin::PeerBye) {
            if (e.diagStage == OnlineDiagStage::FinishAdmission) {
                // Authenticated admission outcome (Stage 4);
                // proofSentAtClose plays no part here.
                return e.byeReason == OB_REJECTED ? S::SlotBusy
                                                  : S::HostEnded;
            }
            if (!e.proofSentAtClose)
                return S::PreProofClosed;  // any reason: the proof
                // was never transmitted, so no BYE reason can
                // establish refusal/slot/version outcomes
            return e.byeReason == OB_AUTH ? S::ProofRefused
                                          : S::HelloStalled;
        }
        if (e.diagOrigin == OnlineDiagOrigin::LocalCrypto)
            return S::LocalSignInError;
    }
    return S::ConnectFailed;  // deprecated fallback
}

OnlineHostAttemptClass OnlineHostDiagClass(const OnlineEvent& e) {
    using C = OnlineHostAttemptClass;
    if (e.kind == OnlineEventKind::AuthFailed) {
        switch (e.diagOrigin) {
            case OnlineDiagOrigin::ProofRejected:
                return C::HostProofRejected;
            case OnlineDiagOrigin::LocalCrypto:
            case OnlineDiagOrigin::LocalInput:
                return C::HostLocalCrypto;
            case OnlineDiagOrigin::VersionMismatch:
                return C::HostVersion;
            default:
                return C::NoAttempt;
        }
    }
    if (e.kind == OnlineEventKind::Closed) {
        if (e.diagOrigin == OnlineDiagOrigin::InvalidData)
            return C::HostInvalidData;
        if (e.diagOrigin == OnlineDiagOrigin::LocalCrypto)
            return C::HostLocalCrypto;
        if (e.diagOrigin == OnlineDiagOrigin::PeerBye) {
            // Exhaustive mapping (brief 4.4.4.1): the host
            // classifies from what it observed, never from what
            // the peer's reason claims.
            if (e.byeReason == OB_VERSION) return C::HostVersion;
            if (e.byeReason > OB_PROTOCOL) return C::HostInvalidData;
            return C::HostAttemptDied;  // 0,2,3,4,5: ended pre-auth
        }
    }
    return C::NoAttempt;
}

// Record one classified host attempt outcome, exactly once per
// attempt (the latch). The counter counts recorded attempts
// attributable to the connecting side; local crypto failures
// update the line but are not counted (brief 4.4.4).
static void RecordHostAttempt(OnlineHostAttemptClass cls, bool& latch) {
    if (cls == OnlineHostAttemptClass::NoAttempt || latch) return;
    latch = true;
    gOnline.hostAttemptClass = cls;
    if (cls != OnlineHostAttemptClass::HostLocalCrypto)
        gOnline.hostAttemptsRecorded++;
    glutPostRedisplay();
}
static void RecordHostAttemptUnlatched(OnlineHostAttemptClass cls) {
    bool latch = false;
    RecordHostAttempt(cls, latch);
}
// Promoted-session slot-busy latch, keyed by generation
// (brief 4.4.4 recording point 2): recording happens at the
// rejection decision, before SendBye, exactly once.
static uint64_t gSlotBusyRecordedGen = 0;
static void RecordHostSlotBusyForGen(uint64_t gen) {
    if (gen != 0 && gen == gSlotBusyRecordedGen) return;
    gSlotBusyRecordedGen = gen;
    RecordHostAttemptUnlatched(OnlineHostAttemptClass::HostSlotBusy);
}

// Terminal joiner landing: initial join -> Failed with
// preferences restored before the phase settles (1D amendment
// moved to the landing, brief 4.3.4); reconnect -> PeerGone
// preserving reconnectability and the held preferences.
static void JoinDiagLanding(OnlineStatus st, uint64_t nowMs,
                            bool reconnect) {
    gAttemptStartMs = 0;
    gOnline.connectAttempt = 0;
    if (reconnect) {
        EnterPeerGone(st, nowMs,
                      gOnline.desynced ? OnlinePeerState::Failed
                                       : OnlinePeerState::Gone);
    } else {
        RestorePreferences();
        gOnline.peerState = OnlinePeerState::NoPeer;
        SetPhase(OnlinePhase::Failed, st);
    }
}

// ---- asynchronous TCP connect machine (brief 4.3.2) ----
// 3 attempts (3 s / 4 s / 5 s, ~1 s gaps), fresh socket per
// attempt, cancellable through teardown, serviced once per
// OnlinePoll with a zero-timeout poll: the UI thread never
// blocks in the connect path. Retry-eligible classes only;
// LocalError is terminal immediately; Connected stops the
// machine permanently (handshake stages own the outcome).
enum class ConnectMachineState { Idle, TcpAttempt, TcpGap };
static ConnectMachineState gConnectState = ConnectMachineState::Idle;
static OnlineSock gConnectSock = OnlineInvalidSock();
static int gConnectAttempt = 0;
static uint64_t gConnectDeadlineMs = 0;
static uint64_t gConnectGapUntilMs = 0;
static bool gConnectForReconnect = false;
static bool gConnectHasPendingResult = false;
static OnlineConnectResult gConnectPendingResult =
    OnlineConnectResult::LocalError;
// Seam S1 script state (test builds only; production attempts
// always take the real-socket path in StartConnectAttempt).
#ifdef STAUNTON_ONLINE_TESTING
static std::vector<OnlineTestConnectStep> gConnectScript;
static size_t gConnectScriptIdx = 0;
static int gConnectScriptStarts = 0;
static bool gConnectScriptAttempt = false;
static OnlineConnectResult gConnectScriptResult =
    OnlineConnectResult::LocalError;
static uint64_t gConnectScriptDoneMs = 0;
#endif

#ifdef STAUNTON_ONLINE_TESTING
void OnlineTestSetConnectScript(
        const std::vector<OnlineTestConnectStep>& steps) {
    gConnectScript = steps;
    gConnectScriptIdx = 0;
    gConnectScriptStarts = 0;
}
void OnlineTestClearConnectScript() {
    gConnectScript.clear();
    gConnectScriptIdx = 0;
}
int OnlineTestConnectScriptStarts() { return gConnectScriptStarts; }
bool OnlineTestConnectMachineActive() {
    return gConnectState != ConnectMachineState::Idle;
}
#endif

static void ClearConnectMachine() {
    if (gConnectSock != OnlineInvalidSock()) {
        OnlineCloseSock(gConnectSock);
        gConnectSock = OnlineInvalidSock();
    }
    gConnectState = ConnectMachineState::Idle;
    gConnectAttempt = 0;
    gConnectHasPendingResult = false;
#ifdef STAUNTON_ONLINE_TESTING
    gConnectScriptAttempt = false;
#endif
    gOnline.connectAttempt = 0;
}

static OnlineStatus TcpStatusFor(OnlineConnectResult r) {
    using S = OnlineStatus;
    switch (r) {
        case OnlineConnectResult::Refused: return S::TcpRefused;
        case OnlineConnectResult::Reset: return S::TcpReset;
        case OnlineConnectResult::Timeout: return S::TcpTimeout;
        case OnlineConnectResult::Unreachable: return S::TcpUnreachable;
        default: return S::TcpLocalError;
    }
}

static void PromoteConnected(uint64_t nowMs) {
    OnlineSock s = gConnectSock;
    gConnectSock = OnlineInvalidSock();
#ifdef STAUNTON_ONLINE_TESTING
    if (gConnectScriptAttempt) {
        // Scripted Connected materialises a real connection to
        // the join target so the handshake proceeds for real.
        s = OnlineConnect(gJoinIp.c_str(), uint16_t(gJoinPort), 3000);
        if (s == OnlineInvalidSock()) {
            gConnectState = ConnectMachineState::Idle;
            JoinDiagLanding(OnlineStatus::TcpLocalError, nowMs,
                            gConnectForReconnect);
            return;
        }
    }
    gConnectScriptAttempt = false;
#endif
    gConnectState = ConnectMachineState::Idle;
    gOnline.connectAttempt = 0;
    uint8_t zeroSid[16] = {};
    gPeer = new OnlineSession(false, gSecret, zeroSid, GameRng, gJoinName);
    gPeerGen = gNextGen++;  // this connection's identity (1C)
    gOnline.peerState = OnlinePeerState::Authenticating;
    gPeer->SetLastKnownPly(gRejoinPly);
    gPeerChan = new OnlineChannel{s, gPeer, {}};
    gPeer->BeginJoin();
    // Handshake re-anchor (brief 4.3.3): the 10 s handshake
    // deadline and the 5 s greeting window run from TCP
    // success, not from Begin.
    gAttemptStartMs = nowMs;
}

static void ConnectAttemptTerminal(OnlineConnectResult r, uint64_t nowMs) {
    gConnectHasPendingResult = false;
    if (r == OnlineConnectResult::Connected) {
        PromoteConnected(nowMs);
        return;
    }
    if (gConnectSock != OnlineInvalidSock()) {
        OnlineCloseSock(gConnectSock);  // fresh socket per attempt
        gConnectSock = OnlineInvalidSock();
    }
#ifdef STAUNTON_ONLINE_TESTING
    gConnectScriptAttempt = false;
#endif
    bool eligible = r == OnlineConnectResult::Refused ||
                    r == OnlineConnectResult::Reset ||
                    r == OnlineConnectResult::Timeout ||
                    r == OnlineConnectResult::Unreachable;
    if (eligible && gConnectAttempt < 3) {
        gConnectState = ConnectMachineState::TcpGap;
        gConnectGapUntilMs = nowMs + 1000;
        return;
    }
    // Final message class = the final attempt's class.
    gConnectState = ConnectMachineState::Idle;
    JoinDiagLanding(TcpStatusFor(r), nowMs, gConnectForReconnect);
}

static void StartConnectAttempt(uint64_t nowMs) {
    gConnectAttempt++;
    gOnline.connectAttempt = gConnectAttempt;
    gOnline.connectAttempts = 3;
    uint64_t budget = gConnectAttempt == 1 ? 3000
                    : gConnectAttempt == 2 ? 4000 : 5000;
    gConnectDeadlineMs = nowMs + budget;
    gConnectState = ConnectMachineState::TcpAttempt;
#ifdef STAUNTON_ONLINE_TESTING
    if (gConnectScriptIdx < gConnectScript.size()) {
        OnlineTestConnectStep step = gConnectScript[gConnectScriptIdx++];
        gConnectScriptStarts++;
        gConnectScriptAttempt = true;
        gConnectScriptResult = step.result;
        gConnectScriptDoneMs = step.result == OnlineConnectResult::Pending
            ? UINT64_MAX : nowMs + step.delayMs;
        gConnectSock = OnlineInvalidSock();
        return;
    }
    gConnectScriptAttempt = false;
#endif
    OnlineConnectResult r = OnlineConnectResult::LocalError;
    gConnectSock = OnlineConnectStart(gJoinIp.c_str(),
                                      uint16_t(gJoinPort), &r);
    if (r != OnlineConnectResult::Pending) {
        // Terminal (or Connected) already: processed at the
        // next Poll service, so Begin's contract (attempt
        // started, phase Connecting) holds uniformly and a
        // cancel before that Poll still wins.
        gConnectPendingResult = r;
        gConnectHasPendingResult = true;
    }
}

static void StartConnectMachine(uint64_t nowMs, bool forReconnect) {
    gConnectAttempt = 0;
    gConnectForReconnect = forReconnect;
    StartConnectAttempt(nowMs);
}

// One zero-timeout service per Poll; bounded transition loop so
// a synthetic-time jump settles deterministically in one Poll.
static void ServiceConnectMachine(uint64_t nowMs) {
    for (int guard = 0; guard < 16; guard++) {
        if (gConnectState == ConnectMachineState::Idle) return;
        if (gConnectState == ConnectMachineState::TcpGap) {
            if (nowMs < gConnectGapUntilMs) return;
            StartConnectAttempt(nowMs);
            continue;
        }
        // TcpAttempt
        if (gConnectHasPendingResult) {
            ConnectAttemptTerminal(gConnectPendingResult, nowMs);
            continue;
        }
#ifdef STAUNTON_ONLINE_TESTING
        if (gConnectScriptAttempt) {
            if (nowMs >= gConnectScriptDoneMs) {
                ConnectAttemptTerminal(gConnectScriptResult, nowMs);
                continue;
            }
            if (nowMs >= gConnectDeadlineMs) {
                ConnectAttemptTerminal(OnlineConnectResult::Timeout, nowMs);
                continue;
            }
            return;
        }
#endif
        OnlineConnectResult r = OnlineConnectPollOnce(gConnectSock);
        if (r == OnlineConnectResult::Pending) {
            if (nowMs >= gConnectDeadlineMs) {
                ConnectAttemptTerminal(OnlineConnectResult::Timeout, nowMs);
                continue;
            }
            return;
        }
        ConnectAttemptTerminal(r, nowMs);
    }
}

// Seam S2: forced initialisation outcome (see header).
#ifdef STAUNTON_ONLINE_TESTING
static bool gTestNetInitForced = false;
static bool gTestNetInitValue = false;
static int gTestNetInitCalls = 0;
void OnlineTestSetNetInitResult(bool ready) {
    gTestNetInitForced = true;
    gTestNetInitValue = ready;
}
void OnlineTestClearNetInitResult() { gTestNetInitForced = false; }
int OnlineTestNetInitCallCount() { return gTestNetInitCalls; }
#endif

void OnlineInit() {
#ifdef STAUNTON_ONLINE_TESTING
    if (gTestNetInitForced) {
        gTestNetInitCalls++;
        gNetReady = gTestNetInitValue;
        return;
    }
#endif
    if (gNetReady) return;
#ifdef STAUNTON_ONLINE_TESTING
    gTestNetInitCalls++;
#endif
    gNetReady = OnlineNetInit();
}
#ifdef STAUNTON_ONLINE_TESTING
void OnlineTestDisableUpnp() { gUpnpEnabled = false; }
#endif

// Fix round test hook: force the UPnP attempt's outcome at
// OnlineHostBegin (see header). Cleared by passing
// mapped=false with reason None.
#ifdef STAUNTON_ONLINE_TESTING
static bool gTestUpnpForced = false;
static bool gTestUpnpMapped = false;
static std::string gTestUpnpExtIp;
static upnp::UpnpFailReason gTestUpnpReason = upnp::UpnpFailReason::NoFailure;
static int gTestUpnpFault = 0;
void OnlineTestForceUpnp(bool mapped, const std::string& externalIp,
                         upnp::UpnpFailReason reason, int faultCode) {
    gTestUpnpForced = mapped || reason != upnp::UpnpFailReason::NoFailure;
    gTestUpnpMapped = mapped;
    gTestUpnpExtIp = externalIp;
    gTestUpnpReason = reason;
    gTestUpnpFault = faultCode;
}
#endif

void OnlineClocksMs(uint32_t& whiteMs, uint32_t& blackMs) {
    whiteMs = uint32_t(state.wc * 1000.0f);
    blackMs = uint32_t(state.bc * 1000.0f);
}

// Build the SYNC move list from the game's coordinate history
// ("e2e4", "e7e8q") - the same list DoMove maintains for live play.
static std::vector<uint8_t> SyncMovesFromHistory() {
    std::vector<uint8_t> out;
    for (const std::string& co : coordHistory) {
        if (co.size() < 4) continue;
        int ff = co[0] - 'a', fr = co[1] - '1';
        int tf = co[2] - 'a', tr = co[3] - '1';
        int from = (7 - fr) * 8 + ff, to = (7 - tr) * 8 + tf;
        int promo = 0;
        if (co.size() > 4) {
            promo = co[4] == 'q' ? QUEEN : co[4] == 'r' ? ROOK :
                    co[4] == 'b' ? BISHOP : KNIGHT;
        }
        out.push_back(uint8_t(from));
        out.push_back(uint8_t(to));
        out.push_back(uint8_t(promo));
    }
    return out;
}

static void SetupOnlineGame(int onlineTc) {
    OnlineInternalMutation internal;
    boardFromOnline = true;  // AI safeguard (1D): this board
                             // is the session's, not local
    tcIndex = kOnlineTcDefs[onlineTc].localTc;
    aiEnabled = false;
    Restart();
    if (kOnlineTcDefs[onlineTc].baseOverrideSec > 0.0f) {
        state.wc = kOnlineTcDefs[onlineTc].baseOverrideSec;
        state.bc = kOnlineTcDefs[onlineTc].baseOverrideSec;
    }
    gEndSent = false;
    gOnline.proposalPending = false;
}

// Forward declaration: the fail-closed teardown lives with the
// event handlers below, but the SYNC senders here also need it -
// an identity that cannot be computed is never sent or registered
// (Round 5 review, Blocker B: every identity call is checked).
static void FailClosedDesync(OnlineSession* sess, uint64_t nowMs);

// SYNC terminal code (Batch 1C extension, ChatGPT-approved):
// 0 live, 1 board-derived (replay must itself end the game),
// 2 draw agreement, 3 White resigned, 4 Black resigned,
// 5 reserved (never sent), 6 legacy resignation (never sent;
// receiving it fails closed), 7 flag fall. Returns false for
// endings that cannot occur online (AI draw, imported PGN
// result): the caller fails closed rather than encoding a
// meaning the payload does not carry.
static bool TerminalCode(uint8_t& out) {
    if (!gameOver) { out = 0; return true; }
    switch (gameEnd.kind) {
    case GameEndKind::FlagFall: out = 7; return true;
    case GameEndKind::Resignation:
        out = gameEnd.side == Side::White ? 3 : 4; return true;
    case GameEndKind::DrawAgreement: out = 2; return true;
    case GameEndKind::Checkmate:
    case GameEndKind::Stalemate:
    case GameEndKind::FiftyMove:
    case GameEndKind::InsufficientMaterial:
    case GameEndKind::Threefold:
        out = 1; return true;
    default: return false;  // DrawAgreementAI / ImportedResult / NoEnd
    }
}

// Draw-offer byte on the wire is ROLE-based (0 none, 1 host
// offered, 2 joiner offered); the manager's drawOfferByWhite
// stays colour-based. Translation happens exactly here and at
// the joiner's SYNC decode (Batch 1C draw-byte fix).
static uint8_t DrawOfferRoleByte() {
    if (!drawOfferPending) return 0;
    bool offererIsWhite = drawOfferByWhite;
    bool hostIsWhite = gOnline.localIsWhite;  // host side only
    return (offererIsWhite == hostIsWhite) ? 1 : 2;
}

static void SendTerminalSyncIfNeeded(uint64_t nowMs) {
    if (gOnline.role != OnlineRole::Host || !gPeer || !gameOver || gEndSent) return;
    // Only on an acknowledged live generation: during a
    // reconnect SYNC cycle HostSendSync already carries the
    // terminal state, and a second SYNC would race its ACK.
    if (!gOnline.sessionLive) return;
    uint8_t terminal = 0;
    if (!TerminalCode(terminal)) { FailClosedDesync(gPeer, nowMs); return; }
    std::vector<uint8_t> moves = SyncMovesFromHistory();
    uint32_t w, b;
    OnlineClocksMs(w, b);
    uint8_t drawByte = DrawOfferRoleByte();
    uint8_t id[32], hist[32];
    if (!OnlineStateId(state, int(moveLog.size()), positionHistory, id) ||
        !OnlineHistoryDigest(positionHistory, hist)) {
        FailClosedDesync(gPeer, nowMs);
        return;
    }
    // The terminal SYNC is acknowledged like any other
    // (Round 6 review): the expected SYNC_ACK is registered
    // before the send, exactly as in HostSendSync - the
    // joiner's handler answers every SYNC it reconstructs.
    gPeer->SeedDrawOffer(drawByte);
    gPeer->SetExpectedSyncAck(uint32_t(moveLog.size()), id, hist);
    gPeer->SendSync(moves, w, b, state.wt, drawByte, terminal,
                    uint32_t(moveLog.size()), id);
    gEndSent = true;
    gOnline.peerState = OnlinePeerState::Syncing;
    gSyncDeadlineMs = nowMs + kSyncTimeoutMs;
}

static void HostSendSync(OnlineSession* sess, uint64_t nowMs) {
    std::vector<uint8_t> moves = SyncMovesFromHistory();
    uint32_t w, b;
    OnlineClocksMs(w, b);
    uint8_t drawByte = DrawOfferRoleByte();
    uint8_t terminal = 0;
    if (!TerminalCode(terminal)) { FailClosedDesync(sess, nowMs); return; }
    uint32_t ply = uint32_t(moveLog.size());
    uint8_t id[32], hist[32];
    if (!OnlineStateId(state, int(ply), positionHistory, id) ||
        !OnlineHistoryDigest(positionHistory, hist)) {
        // A zero-filled identity is not an identity: nothing is
        // registered, nothing is sent, the session fails closed.
        FailClosedDesync(sess, nowMs);
        return;
    }
    // Seed the fresh session with the standing offer (role
    // code) so the joiner's post-reconnect accept/decline
    // validates host-side (Batch 1C).
    sess->SeedDrawOffer(drawByte);
    sess->SetExpectedSyncAck(ply, id, hist);
    sess->SendSync(moves, w, b, state.wt, drawByte, terminal, ply, id);
    if (terminal != 0) gEndSent = true;  // carried by this SYNC
    gOnline.peerState = OnlinePeerState::Syncing;
    gSyncDeadlineMs = nowMs + kSyncTimeoutMs;
}

// ------------------------------------------------------------------
// The connect code for an address the host has settled on
// (fix round: built at Begin when ready, or at the gate's
// exits - never while gated).
static std::string BuildConnectCode(const std::string& addr) {
    return addr + ":" + std::to_string(gOnline.port) + "#" +
           B64UrlEncode(gSecret, 32);
}

OnlineStatus OnlineManualAddrStatus(bool addrPrivate, bool mapped,
                                    bool addrMatches) {
    if (addrPrivate) return OnlineStatus::CgnatWarning;
    if (!mapped) return OnlineStatus::ManualForward;
    return addrMatches ? OnlineStatus::HostingWait
                       : OnlineStatus::AddrMismatch;
}

bool OnlineValidIpv4(const std::string& s) {
    int parts = 0;
    size_t i = 0;
    while (i <= s.size()) {
        size_t dot = s.find('.', i);
        std::string part = s.substr(i, dot == std::string::npos ? dot : dot - i);
        if (part.empty() || part.size() > 3) return false;
        int v = 0;
        for (char c : part) {
            if (c < '0' || c > '9') return false;
            v = v * 10 + (c - '0');
        }
        if (v > 255) return false;
        parts++;
        if (dot == std::string::npos) break;
        i = dot + 1;
    }
    return parts == 4;
}

bool OnlineHostBegin(int colourChoice, int tcIndexOnline, int port,
                     bool publicMode, const std::string& manualIp,
                     bool pauseClocksInMenus) {
    // Validation lives at the operation boundary, not only in
    // the UI (Round 4 review): out-of-range values and an invalid
    // nonempty manual address are rejected outright - an invalid
    // manual address never silently becomes a different code.
    if (port < 1024 || port > 65535) return false;
    if (colourChoice < 0 || colourChoice > 2) return false;
    if (tcIndexOnline < 0 || tcIndexOnline >= ONLINE_TC_COUNT) return false; // same accept/reject set as the old > 3 bound
    if (!manualIp.empty() && !OnlineValidIpv4(manualIp)) return false;
    OnlineInit();
    if (!gNetReady) {
        // Honest local message, rendered by the host setup
        // ON_STATUS row (brief 4.8). No teardown, no
        // preference capture: a failed Begin holds nothing.
        gOnline.status = OnlineStatus::NetUnavailable;
        return false;
    }
    OnlineShutdown();  // full teardown of any prior role (M1);
                       // restores any prior snapshot first
    CapturePreferences();  // 1D: before anything can overwrite
    if (!OnlineSession::MakeSessionParams(GameRng, gSecret, gSid)) {
        RestorePreferences();  // failed Begin holds nothing
        return false;
    }
    uint16_t bound = 0;
    gListener = OnlineListen(uint16_t(port), &bound);
    if (gListener == OnlineInvalidSock()) {
        // The secret was already generated; do not leave it in
        // the globals with no session to own it.
        CryptoBurn(gSecret, sizeof gSecret);
        CryptoBurn(gSid, sizeof gSid);
        RestorePreferences();
        return false;
    }
    gOnline = OnlineGameState{};
    gOnline.role = OnlineRole::Host;
    gOnline.port = int(bound);
    gOnline.tcIndex = tcIndexOnline;
    gOnline.colourChoice = colourChoice;
    gOnline.pauseClocksInMenus = pauseClocksInMenus;
    gOnline.publicMode = publicMode;
    std::string extIp;
    bool mapped = false, owned = false;
    upnp::UpnpFailReason reason = upnp::UpnpFailReason::NoFailure;
    int fault = 0;
    if (publicMode && gUpnpEnabled) {
        // Session-unique ownership marker for the mapping's
        // description: the full (non-secret) session ID in
        // hex. A later teardown deletes only an entry still
        // carrying this exact marker.
        std::string marker = "Staunton-";
        char hex[3];
        for (int i = 0; i < 16; i++) {
            snprintf(hex, sizeof hex, "%02x", gSid[i]);
            marker += hex;
        }
#ifdef STAUNTON_ONLINE_TESTING
        if (gTestUpnpForced) {
            mapped = gTestUpnpMapped;
            extIp = gTestUpnpExtIp;
            reason = gTestUpnpReason;
            fault = gTestUpnpFault;
        } else
#endif
        {
            mapped = upnp::AddMappingEx(int(bound), extIp, owned, marker,
                                        reason, fault);
        }
    } else if (publicMode) {
        reason = upnp::UpnpFailReason::NoGateway; // UPnP disabled (test hook): nothing answered
    }
    gOnline.upnpOk = mapped;
    gOnline.upnpReason = reason;
    gOnline.upnpFaultCode = fault;
    // The address the code carries, per Brief v3 (see header),
    // gated since the fix round: a code that cannot work is
    // never presented as ready.
    std::string addr;
    OnlineStatus st;
    bool ready = false;
    if (!publicMode) {
        addr = upnp::LocalIp();
        st = OnlineStatus::HostingWait;
        ready = true;
    } else if (!manualIp.empty()) {
        // The status judges the address actually placed in the
        // code and its relationship to the mapping (Round 5
        // review): a mapping for a DIFFERENT external address
        // does not make this code reachable, and the user is
        // told so instead of seeing ordinary readiness.
        addr = manualIp;
        st = OnlineManualAddrStatus(upnp::IpIsPrivateOrShared(manualIp),
                                    mapped, mapped && extIp == manualIp);
        ready = true;
    } else if (mapped && !upnp::IpIsPrivateOrShared(extIp)) {
        addr = extIp;
        st = OnlineStatus::HostingWait;
        ready = true;
    } else {
        // The host gate: no code is built or shown. The
        // listener stays open (a peer cannot authenticate
        // without the secret, and the secret was never
        // shared), and the host screen explains from
        // upnpReason until the player chooses an exit.
        if (mapped) gOnline.upnpReason = upnp::UpnpFailReason::SharedAddress;
        addr = extIp; // informational: the router's address, if any
        st = OnlineStatus::HostGate;
        fprintf(stderr, "[online] UPnP host mapping failed: reason=%s fault=%d\n",
                upnp::UpnpReasonName(gOnline.upnpReason), fault);
    }
    gOnline.externalIp = addr;
    gOnline.cgnat = st == OnlineStatus::CgnatWarning ||
                    gOnline.upnpReason == upnp::UpnpFailReason::SharedAddress;
    gOnline.codeReady = ready;
    gOnline.connectCode = ready ? BuildConnectCode(addr) : "";
    SetPhase(OnlinePhase::Hosting, st);
    return true;
}

// The gate's same-network exit: build the LAN code and
// label the session same-network (publicMode false), so
// the code is never mistaken for an internet code.
// ChatGPT delta round (NIT 1): the shared-address path can
// reach the gate with a mapping already created - a LAN
// session has no use for it, so it is retired here through
// the verified cleanup path. If removal cannot be
// confirmed the record is retained as pending cleanup
// (retried in the background, never renewed - a LAN
// session must not keep a public forward alive).
bool OnlineHostChooseLan() {
    if (gOnline.role != OnlineRole::Host ||
        gOnline.phase != OnlinePhase::Hosting || gOnline.codeReady)
        return false;
    if (upnp::MappingRecordActive()) {
        upnp::RemoveMapping();
        if (upnp::MappingRecordActive()) {
            upnp::MarkPendingCleanup();
            fprintf(stderr, "[online] LAN choice: UPnP mapping removal "
                            "unconfirmed; retrying in background\n");
        }
    }
    gOnline.upnpOk = false;
    gOnline.publicMode = false;
    gOnline.externalIp = upnp::LocalIp();
    gOnline.cgnat = false;
    gOnline.codeReady = true;
    gOnline.connectCode = BuildConnectCode(gOnline.externalIp);
    SetPhase(OnlinePhase::Hosting, OnlineStatus::HostingWait);
    return true;
}

// The gate's manual exit: the code is built from the
// entered address and judged exactly as a manual address
// at Begin is (OnlineManualAddrStatus).
bool OnlineHostSetManualIp(const std::string& ip) {
    if (gOnline.role != OnlineRole::Host ||
        gOnline.phase != OnlinePhase::Hosting || gOnline.codeReady)
        return false;
    if (!OnlineValidIpv4(ip)) return false;
    OnlineStatus st = OnlineManualAddrStatus(
        upnp::IpIsPrivateOrShared(ip), gOnline.upnpOk,
        gOnline.upnpOk && gOnline.externalIp == ip);
    gOnline.externalIp = ip;
    gOnline.cgnat = st == OnlineStatus::CgnatWarning;
    gOnline.codeReady = true;
    gOnline.connectCode = BuildConnectCode(ip);
    SetPhase(OnlinePhase::Hosting, st);
    return true;
}

// Overwrite a string's contents before it is released
// (defence in depth, Round 5 review): the connect code carries
// the session secret in text form, so plain string destruction
// is not enough when a session ends.
static void WipeString(std::string& s) {
    if (!s.empty()) CryptoBurn(s.data(), s.size());
    s.clear();
}

// The one teardown (Batch 1A): idempotent and
// role-independent. Every exit route lands here - Leave,
// Cancel, mode switch, cross-role Begin, window close and
// process shutdown - so no resource's cleanup depends on
// which role happens to be recorded when it runs. The
// invitation secret dies with the session (Round 4 review):
// it must not linger in the manager's globals.
static void OnlineTeardown() {
    // Connect machine first: during the TCP stage there is a
    // socket but no peer, so DestroyPeer alone is insufficient
    // (brief 4.3.4). Idempotent; a Poll after teardown no-ops.
    ClearConnectMachine();
    gSlotBusyRecordedGen = 0;
    if (gPeer) { gPeer->SendBye(OB_HOST_EXIT); if (gPeerChan) gPeerChan->Flush(0, 300); }
    DestroyPeer();
    for (auto& p : gPending) DestroyPending(p);
    gPending.clear();
    if (gListener != OnlineInvalidSock()) { OnlineCloseSock(gListener); gListener = OnlineInvalidSock(); }
    // Mapping removal is retried here, at the last moment it
    // can be: a transient router silence must not strand a
    // forward. The finite lease is the backstop if even this
    // fails (Batch 1A, M2).
    // One immediate attempt only: each SOAP stage can take
    // its full timeout against a dead router, and Leave /
    // window-close must not stall on retries the background
    // pending-cleanup path already provides (round 3).
    upnp::RemoveMapping();
    if (upnp::MappingRecordActive()) {
        // Pending cleanup (1A review): removal keeps retrying
        // with backoff while the app runs, and the record is
        // never renewed, so a finite lease really can expire.
        upnp::MarkPendingCleanup();
        fprintf(stderr, "[online] UPnP mapping removal failed; "
                        "retrying in background\n");
    }
    CryptoBurn(gSecret, sizeof gSecret);
    CryptoBurn(gSid, sizeof gSid);
    WipeString(gOnline.connectCode);
    gOnline = OnlineGameState{};
    RestorePreferences();  // 1D M5: exactly once, only if held;
                           // window-close route lands here too
    gDesyncGen = 0;
    gAttemptStartMs = 0;
    gSyncDeadlineMs = 0;
    gPeerSinceMs = 0;
    gEndSent = false;
    gRejoinPly = 0xFFFFFFFFu;
    gAttempts.clear();  // rate-limit window is per session
}

void OnlineHostCancel() { OnlineTeardown(); }

void OnlineHostStartGame() {
    if (gOnline.role != OnlineRole::Host || !gPeer) return;
    if (gOnline.phase != OnlinePhase::PeerWaiting) return;
    bool hostWhite;
    if (gOnline.colourChoice == 0) hostWhite = true;
    else if (gOnline.colourChoice == 1) hostWhite = false;
    else { uint8_t r = 0; GameRng(&r, 1); hostWhite = (r & 1) == 0; }
    gOnline.localIsWhite = hostWhite;
    SetupOnlineGame(gOnline.tcIndex);
    uint8_t id0[32];
    if (!OnlineStateId(state, 0, positionHistory, id0)) {
        // Cannot establish the initial identity: START is never
        // sent and the waiting peer is refused; hosting itself
        // stays up so the player can try again.
        gPeer->SendBye(OB_PROTOCOL);
        if (gPeerChan) gPeerChan->Flush(0, 100);
        DestroyPeer();
        SetPhase(OnlinePhase::Hosting, OnlineStatus::Desync);
        return;
    }
    gPeer->SetAuthoritativeState(0, id0);
    uint32_t w, b;
    OnlineClocksMs(w, b);
    gPeer->SendStart(hostWhite, gOnline.tcIndex, id0, w, b,
                     gOnline.pauseClocksInMenus);
    gOnline.sessionLive = false;  // until the joiner's START_ACK
    gOnline.peerState = OnlinePeerState::Syncing;  // ack window:
    // a second candidate cannot displace it (1C D4)
    gSyncDeadlineMs = gNowMs + kSyncTimeoutMs;
    // Clock and status freeze until START_ACK verifies (1C fix
    // round): peerGone is the clock/input freeze the UI tick
    // reads, and Connected is claimed only on acknowledgement -
    // the same rule reconnect SYNC already followed. The
    // joiner, which acknowledges inside its Start handler,
    // extrapolates its display from the START snapshot; the
    // host's authoritative clock does not run against a peer
    // that has not yet confirmed the state.
    gOnline.peerGone = true;
    gOnline.peerGoneSinceMs = gNowMs ? gNowMs : 1;
    ui = UI_GAME;
    PawnNoteGameEntered(); // online game entered: Press-me cue retired, tutorial untouched
    SetPhase(OnlinePhase::InGame, OnlineStatus::Syncing);
}

void OnlineHostRejectPeer() {
    if (!gPeer) return;
    gPeer->SendBye(OB_REJECTED);
    if (gPeerChan) gPeerChan->Flush(0, 300);
    DestroyPeer();
    gOnline.peerState = OnlinePeerState::NoPeer;
    SetPhase(OnlinePhase::Hosting, OnlineStatus::HostingWait);
}

// ------------------------------------------------------------------
bool OnlineJoinBegin(const std::string& code, const std::string& name) {
    // Double-press guard: while the connect machine runs, a
    // second Begin is refused with no state change (the UI
    // offers no Connect row during Connecting, but the manager
    // does not rely on the UI).
    if (gConnectState != ConnectMachineState::Idle) return false;
    // Stage 0 before the net-init check (brief 4.2.1): a
    // damaged code reports its damage even on a machine whose
    // network stack failed to initialise. Neither failure
    // tears down a prior role or captures preferences.
    ParsedCode pc;
    OnlineStatus reason = OnlineStatus::BadCode;
    if (!ParseCode(code, pc, reason)) {
        gOnline.status = reason;
        return false;
    }
    OnlineInit();
    if (!gNetReady) {
        CryptoBurn(pc.secret, sizeof pc.secret);
        gOnline.status = OnlineStatus::NetUnavailable;
        return false;
    }
    OnlineShutdown();  // full teardown of any prior role (M1)
    CapturePreferences();
    memcpy(gSecret, pc.secret, 32);
    CryptoBurn(pc.secret, sizeof pc.secret);  // stack copy (M4)
    gJoinIp = pc.ip;
    gJoinPort = pc.port;
    gJoinName = name;
    gRejoinPly = 0xFFFFFFFFu;
    gOnline = OnlineGameState{};
    gOnline.role = OnlineRole::Joiner;
    gOnline.port = pc.port;
    SetPhase(OnlinePhase::Connecting, OnlineStatus::Connecting);
    // Returns true when the attempt has STARTED (brief 4.3.4):
    // the manager owns the secret copy from here, so the UI
    // wipes its copy at attempt start. Terminal landings (and
    // the preference restore) happen in OnlinePoll.
    uint64_t now = gNowMs ? gNowMs : uint64_t(glutGet(GLUT_ELAPSED_TIME));
    StartConnectMachine(now, false);
    return true;
}

void OnlineJoinCancel() { OnlineTeardown(); }

void OnlineReconnect() {
    if (gOnline.role != OnlineRole::Joiner) return;
    // Live PeerGone, or a terminal game still owed its SYNC
    // cycle (Finished+Gone/Failed, 1D) - but never after an
    // intentional final Leave (D4b): that session is retired.
    bool reconnectable =
        gOnline.phase == OnlinePhase::PeerGone ||
        (gOnline.phase == OnlinePhase::Finished && gOnline.peerGone &&
         (gOnline.peerState == OnlinePeerState::Gone ||
          gOnline.peerState == OnlinePeerState::Failed));
    if (!reconnectable) return;
    if (gOnline.status == OnlineStatus::HostEnded ||
        gOnline.status == OnlineStatus::PeerLeft ||
        gOnline.status == OnlineStatus::LegacySession) return;
    // LegacySession is final (1C code 6, 1D fix): unsupported
    // terminal semantics fail closed without SYNC_ACK and must
    // not invite repeated reconnects against the same peer.
    if (gOnline.reconnecting) return;  // one attempt at a time (D2):
    // a second press during the attempt (incl. its SYNC cycle
    // and its TCP retries) is refused, never parallel
    DestroyPeer();
    gRejoinPly = uint32_t(moveLog.size());
    uint64_t now = gNowMs ? gNowMs : uint64_t(glutGet(GLUT_ELAPSED_TIME));
    gOnline.reconnecting = true;  // covers the machine's whole run;
    // cleared by the landing funnels / authentication as today
    gOnline.status = OnlineStatus::Reconnecting;
    glutPostRedisplay();
    StartConnectMachine(now, true);
}

void OnlineShutdown() { OnlineTeardown(); }

bool OnlineSessionActive() { return gOnline.role != OnlineRole::Off; }

// Batch 1B mutation firewall gate (see online_game.h).
bool OnlineLocalMutationBlocked() {
    return OnlineSessionActive() && gInternalMutationDepth == 0;
}

// ------------------------------------------------------------------
bool OnlineActive() {
    return gOnline.role != OnlineRole::Off &&
           (gOnline.phase == OnlinePhase::InGame ||
            gOnline.phase == OnlinePhase::PeerGone ||
            gOnline.phase == OnlinePhase::Finished);
}
bool OnlineHumanTurn() {
    if (!OnlineActive() || gOnline.peerGone || gameOver) return false;
    // The host plays only once the peer has confirmed the state
    // (START_ACK / SYNC_ACK): a commit sent before that is one the
    // joiner must reject, so the move waits the few milliseconds
    // for the acknowledgement instead. The joiner needs no such
    // wait - it acknowledges inside its Start/Sync handlers,
    // before its phase ever becomes InGame.
    if (gOnline.role == OnlineRole::Host && !gOnline.sessionLive) return false;
    return state.wt == gOnline.localIsWhite;
}

bool OnlineLocalMove(int from, int to, int promo) {
    if (!OnlineActive() || !gPeer) return false;
    if (!OnlineHumanTurn()) return true;  // swallowed: not our turn
    if (gOnline.role == OnlineRole::Host) {
        GameState scratch = state;
        Move applied;
        if (!OnlineTryMove(scratch, from, to, promo, &applied)) return true;
        { OnlineInternalMutation internal; DoMove(applied, false, PAWN_SRC_PLAYER); }
        if (gameOver) NoteOnlineTerminal();  // board-derived (1D)
        uint32_t ply = uint32_t(moveLog.size());
        uint8_t id[32];
        if (!OnlineStateId(state, int(ply), positionHistory, id)) {
            FailClosedDesync(gPeer, uint64_t(glutGet(GLUT_ELAPSED_TIME)));
            return true;
        }
        gPeer->SetAuthoritativeState(ply, id);
        uint32_t w, b;
        OnlineClocksMs(w, b);
        gPeer->SendCommit(from, to, promo, ply, id, w, b);
        return true;
    }
    if (gOnline.proposalPending) return true;
    uint8_t id[32];
    if (!OnlineStateId(state, int(moveLog.size()), positionHistory, id)) {
        FailClosedDesync(gPeer, uint64_t(glutGet(GLUT_ELAPSED_TIME)));
        return true;
    }
    gPeer->SendPropose(from, to, promo, uint32_t(moveLog.size()), id);
    gOnline.proposalPending = true;
    return true;
}

// Record the local player's resignation with the LOCAL colour
// as resigner (never state.wt: online, either side may resign
// on either turn). Runs inside the internal-mutation scope:
// an explicitly permitted authoritative Online operation (1C
// D7), not a weakening of the 1B firewall.
static void RecordLocalResign() {
    OnlineInternalMutation internal;
    gameOver = true;
    gameResult = gOnline.localIsWhite ? "0-1" : "1-0";
    aiPending = false;
    aiAfterAnim = false;
    HintInvalidate();
    SetGameStatus(GS_RESIGNED);
    gameStatus.payload.side = SideOfWt(gOnline.localIsWhite);
    gameEnd.kind = GameEndKind::Resignation;
    gameEnd.side = gameStatus.payload.side;
    drawOfferPending = false;
    Snd(2);
    NoteOnlineTerminal();
    glutPostRedisplay();
}

bool OnlineLocalResign() {
    if (!OnlineActive() || gameOver) return false;
    if (gOnline.peerGone || !gPeer) {
        // Disconnected: joiner refused (nothing recorded); host
        // resignation is authoritative and retained for the
        // next terminal SYNC, independent of any peer object.
        if (gOnline.role != OnlineRole::Host) return false;
        RecordLocalResign();
        gEndSent = false;
        return true;
    }
    if (!gPeer->SendResign()) return false;  // gate refused: no record
    RecordLocalResign();
    return true;
}
bool OnlineLocalDrawOffer() {
    if (!OnlineActive() || gameOver || gOnline.peerGone || !gPeer)
        return false;  // no live peer to receive it (both roles)
    return gPeer->SendDrawOffer();
}
bool OnlineLocalDrawAnswer(bool accept) {
    if (!OnlineActive() || gameOver || gOnline.peerGone || !gPeer)
        return false;
    return accept ? gPeer->SendDrawAccept() : gPeer->SendDrawDecline();
}

// ------------------------------------------------------------------
static void EndGameByPeerResign() {
    gameOver = true;
    gameResult = gOnline.localIsWhite ? "1-0" : "0-1";
    HintInvalidate();
    SetGameStatus(GS_RESIGNED);
    gameStatus.payload.side = SideOfWt(!gOnline.localIsWhite);
    gameEnd.kind = GameEndKind::Resignation;
    gameEnd.side = gameStatus.payload.side;
    Snd(2);
    NoteOnlineTerminal();  // also clears drawOfferPending (1D)
    glutPostRedisplay();
}
static void EndGameByAgreedDraw() {
    gameOver = true;
    gameResult = "1/2-1/2";
    HintInvalidate();
    SetGameStatus(GS_DRAW_AGREED);
    gameEnd.kind = GameEndKind::DrawAgreement;
    Snd(2);
    NoteOnlineTerminal();
    glutPostRedisplay();
}

// Fail closed on a state divergence: a committed move that cannot
// be applied, a commit whose resulting identity does not match, or
// a SYNC snapshot that does not rebuild to its claimed identity.
// Batch 1C: the latch poisons THIS GENERATION only. It is set
// first so no later event from this connection - including events
// already queued in the same drain batch - is processed against a
// registration the protocol has already advanced; then the
// connection is closed with a protocol BYE and the poll loop
// tears the peer down this same tick. Recovery is a fresh
// generation: reconnect + fresh authentication + SYNC rebuild,
// whose events the old latch must not discard.
static void FailClosedDesync(OnlineSession* sess, uint64_t nowMs) {
    if (sess != gPeer) return;  // a stale generation cannot
                                // poison its successor
    gOnline.desynced = true;
    gDesyncGen = gPeerGen;
    gOnline.sessionLive = false;
    gOnline.peerGone = true;
    gOnline.peerState = OnlinePeerState::Failed;
    gOnline.status = OnlineStatus::Desync;
    sess->SendBye(OB_PROTOCOL);
    if (gPeerChan) gPeerChan->Flush(nowMs, 100);
}

// Legacy terminal semantics (pre-1C resignation code 6): fail
// closed WITHOUT a SYNC_ACK and with an honest unsupported
// status - never guess the resigning side, and never present
// it as an ordinary desync inviting endless retries (1C).
static void FailLegacyTerminal(OnlineSession* sess, uint64_t nowMs) {
    if (sess != gPeer) return;
    gOnline.desynced = true;
    gDesyncGen = gPeerGen;
    gOnline.sessionLive = false;
    gOnline.peerGone = true;
    gOnline.peerState = OnlinePeerState::Failed;
    gOnline.status = OnlineStatus::LegacySession;
    sess->SendBye(OB_PROTOCOL);
    if (gPeerChan) gPeerChan->Flush(nowMs, 100);
}

// Intentional remote Leave is final (Batch 1D, D4b - owner
// ruling: Leave means leave, both directions; no resignation
// is recorded). Two distinct operations (ChatGPT 1D review):
// (1) retire reconnectability IMMEDIATELY - peer/pending
// destroyed, listener closed, secret/SID burned, UPnP mapping
// removed, so the old code can never rejoin; (2) local
// ownership/presentation is PRESERVED - role, board, result,
// PeerLeft/HostEnded status, the 1B firewall and the held
// preference snapshot all stay until THIS player chooses
// Leave, whose teardown restores preferences. Calling the
// full OnlineTeardown here would reset the presentation and
// restore early, so it is deliberately not called.
static void RetireAfterRemoteLeave(OnlineStatus st, uint64_t nowMs) {
    ClearConnectMachine();
    DestroyPeer();
    for (auto& pd : gPending) DestroyPending(pd);
    gPending.clear();
    if (gListener != OnlineInvalidSock()) {
        OnlineCloseSock(gListener);
        gListener = OnlineInvalidSock();
    }
    upnp::RemoveMapping();
    if (upnp::MappingRecordActive()) upnp::MarkPendingCleanup();
    CryptoBurn(gSecret, sizeof gSecret);
    CryptoBurn(gSid, sizeof gSid);
    WipeString(gOnline.connectCode);
    gOnline.desynced = false;
    gDesyncGen = 0;
    gOnline.reconnecting = false;
    gOnline.sessionLive = false;
    gOnline.peerGone = true;
    gOnline.peerState = OnlinePeerState::Gone;
    if (gOnline.peerGoneSinceMs == 0)
        gOnline.peerGoneSinceMs = nowMs ? nowMs : 1;
    gAttemptStartMs = 0;
    gSyncDeadlineMs = 0;
    gEndSent = false;
    bool finished = gameOver ||
                    gOnline.phase == OnlinePhase::Finished;
    gOnline.phase = finished ? OnlinePhase::Finished
                             : OnlinePhase::Failed;
    gOnline.remoteRetired = true;  // ownership outlives phase
    gOnline.status = st;  // HostEnded (joiner) / PeerLeft (host)
    drawOfferPending = false;
    glutPostRedisplay();
}

static void HandlePeerEvent(OnlineSession* sess, uint64_t gen,
                            const OnlineEvent& e, uint64_t nowMs) {
    // Generation isolation (1C): only the current peer
    // generation's events may touch the game. An event queued
    // by a replaced connection is discarded whole - board,
    // clocks, status and the new generation's state unchanged.
    if (sess != gPeer || gen != gPeerGen) return;
    // Every mutation a peer event causes is the session's own
    // (commits, SYNC reconstruction, terminal state): the 1B
    // firewall allowance covers the whole handler.
    OnlineInternalMutation internal;
    // Desync guard, generation-scoped: once this generation
    // failed closed, no ordinary event from it may touch the
    // game again - including events queued behind the diverging
    // commit in the same drain batch. Only Closed still runs,
    // for teardown bookkeeping. A NEW generation's events are
    // not subject to the old latch (its Authenticated clears it).
    if (gOnline.desynced && gen == gDesyncGen &&
        e.kind != OnlineEventKind::Closed) return;
    switch (e.kind) {
    case OnlineEventKind::Authenticated:
        gOnline.peerName = e.peerName;  // display only; the secret
                                        // is identity, name may
                                        // change on reconnect (D5)
        NoteGenerationAuthenticated(nowMs);
        if (gOnline.role == OnlineRole::Host) {
            if (gOnline.phase == OnlinePhase::Hosting) {
                if (!gOnline.codeReady) {
                    // Defensive (fix round): a peer authenticated
                    // while the host gate was still up - it can
                    // only have arrived over the local network
                    // with the secret, so settle the session as
                    // same-network and build the code the
                    // PeerWaiting screen displays. The code row
                    // must never render empty.
                    gOnline.publicMode = false;
                    gOnline.externalIp = upnp::LocalIp();
                    gOnline.cgnat = false;
                    gOnline.codeReady = true;
                    gOnline.connectCode = BuildConnectCode(gOnline.externalIp);
                }
                gOnline.peerState = OnlinePeerState::Live;
                SetPhase(OnlinePhase::PeerWaiting, OnlineStatus::PeerWaiting);
            } else if ((gOnline.phase == OnlinePhase::InGame ||
                        gOnline.phase == OnlinePhase::PeerGone ||
                        gOnline.phase == OnlinePhase::Finished) &&
                       e.peerLastPly != 0xFFFFFFFFu) {
                // Rejoiner: SYNC first, Connected only after the
                // ACK verifies. Until then peerGone stays true -
                // clocks frozen, input gated, status Syncing.
                // A terminal game stays Finished through the
                // whole cycle (Finished+Syncing, 1D).
                gOnline.peerGone = true;
                gOnline.sessionLive = false;
                if (gOnline.phase != OnlinePhase::Finished)
                    gOnline.phase = OnlinePhase::PeerGone;
                gOnline.status = OnlineStatus::Syncing;
                HostSendSync(sess, nowMs);
                glutPostRedisplay();
            } else {
                // Automatic admission rejection (brief 4.4.4
                // recording point 2): record HostSlotBusy at
                // the decision, BEFORE SendBye, exactly once
                // per generation. The manual Reject action
                // records nothing.
                RecordHostSlotBusyForGen(gen);
                sess->SendBye(OB_REJECTED);  // a second fresh joiner mid-game
            }
        } else {
            gAttemptStartMs = 0;  // handshake complete
            if (gOnline.phase == OnlinePhase::Connecting) {
                gOnline.peerState = OnlinePeerState::Syncing;
                // No START deadline (owner directive, 13 Dec
                // 2026): waiting for the host to press Start is
                // guarded by the heartbeat, not a clock. The
                // joiner stays connected while PONGs flow and
                // may Leave at any time; only a provably stale
                // peer (host vanished) ends the wait. Bounded
                // deadlines remain where a real cycle must
                // complete: handshake, reconnect SYNC, and the
                // host's START->ACK window.
                gSyncDeadlineMs = 0;
                SetPhase(OnlinePhase::WaitingStart, OnlineStatus::WaitingStart);
            } else if (gOnline.phase == OnlinePhase::PeerGone ||
                       gOnline.phase == OnlinePhase::Finished) {
                // Reconnect authenticated; the SYNC cycle is the
                // remaining gate. Attempt stays "in progress"
                // (no duplicate Reconnect) until it resolves.
                // Finished stays Finished (1D orthogonality).
                gOnline.peerState = OnlinePeerState::Syncing;
                gOnline.status = OnlineStatus::Syncing;
                gSyncDeadlineMs = nowMs + kSyncTimeoutMs;
                glutPostRedisplay();
            }
        }
        break;
    case OnlineEventKind::AuthFailed:
        // Mapped by provenance (brief 4.2.4): version ->
        // VersionMismatch, local crypto/input ->
        // LocalSignInError, host-proof mismatch ->
        // HostProofInvalid. Never the generic AuthFailed.
        if (gOnline.role == OnlineRole::Joiner &&
            gOnline.phase == OnlinePhase::Connecting)
            JoinDiagLanding(OnlineJoinerDiagStatus(e), nowMs, false);
        else if (gOnline.role == OnlineRole::Joiner &&
                 (gOnline.phase == OnlinePhase::PeerGone ||
                  gOnline.phase == OnlinePhase::Finished))
            JoinDiagLanding(OnlineJoinerDiagStatus(e), nowMs, true);
        break;
    case OnlineEventKind::StartReceived:
        gOnline.tcIndex = e.tcIndex;
        gOnline.pauseClocksInMenus = e.pauseClocksInMenus;
        SetupOnlineGame(e.tcIndex);
        state.wc = e.whiteClockMs / 1000.0f;
        state.bc = e.blackClockMs / 1000.0f;
        gOnline.localIsWhite = !e.hostColourIsWhite;
        // No SetAuthoritativeState here: the protocol registered
        // the START state atomically, and this event may be
        // drained after the first commit already advanced it -
        // re-registering ply 0 would rewind the gate.
        if (!sess->SendStartAck(0, e.positionId)) {
            FailClosedDesync(sess, nowMs);
            break;
        }
        gOnline.peerGone = false;
        gOnline.peerGoneSinceMs = 0;
        gOnline.peerState = OnlinePeerState::Live;
        gSyncDeadlineMs = 0;
        ui = UI_GAME;
        PawnNoteGameEntered(); // online game entered: Press-me cue retired, tutorial untouched
        SetPhase(OnlinePhase::InGame, OnlineStatus::Connected);
        break;
    case OnlineEventKind::ProposeReceived: {
        GameState scratch = state;
        Move applied;
        if (!OnlineTryMove(scratch, e.from, e.to, e.promo, &applied)) {
            sess->SendReject(OR_ILLEGAL);
            break;
        }
        DoMove(applied, false, 2);
        if (gameOver) NoteOnlineTerminal();
        uint32_t ply = uint32_t(moveLog.size());
        uint8_t id[32];
        if (!OnlineStateId(state, int(ply), positionHistory, id)) {
            FailClosedDesync(sess, nowMs);
            break;
        }
        sess->SetAuthoritativeState(ply, id);
        uint32_t w, b;
        OnlineClocksMs(w, b);
        sess->SendCommit(e.from, e.to, e.promo, ply, id, w, b);
        break;
    }
    case OnlineEventKind::MoveCommitted: {
        Move found;
        bool have = false;
        for (const Move& m : LegalMoves(state, state.wt))
            if (m.from == e.from && m.to == e.to && m.promo == e.promo) { found = m; have = true; break; }
        if (!have) { FailClosedDesync(sess, nowMs); break; }
        DoMove(found, false, 2);
        state.wc = e.whiteClockMs / 1000.0f;
        state.bc = e.blackClockMs / 1000.0f;
        uint8_t id[32];
        if (!OnlineStateId(state, int(moveLog.size()), positionHistory, id) ||
            memcmp(id, e.positionId, 32) != 0) {
            FailClosedDesync(sess, nowMs);
            break;
        }
        gOnline.proposalPending = false;
        if (gameOver) NoteOnlineTerminal();
        break;
    }
    case OnlineEventKind::MoveRejected:
        gOnline.proposalPending = false;
        break;
    case OnlineEventKind::Resigned:
        EndGameByPeerResign();
        break;
    case OnlineEventKind::DrawOffered:
        drawOfferPending = true;
        drawOfferByWhite = !gOnline.localIsWhite;
        SetGameStatus(GS_DRAW_OFFER_OPEN);
        gameStatus.payload.side = SideOfWt(gOnline.localIsWhite);
        glutPostRedisplay();
        break;
    case OnlineEventKind::DrawAccepted:
        EndGameByAgreedDraw();
        break;
    case OnlineEventKind::DrawDeclined:
        drawOfferPending = false;
        lastDrawDeclinePly = int(moveLog.size());
        SetGameStatus(GS_SIDE_TO_MOVE);
        glutPostRedisplay();
        break;
    case OnlineEventKind::ClockSnapshot:
        // Pre-game PONGs carry no meaningful clock snapshot
        // (the host only sets one in game); applying it in
        // WaitingStart would zero the display clocks until
        // START overwrites them. In-game only.
        if (gOnline.role == OnlineRole::Joiner && !gOnline.peerGone &&
            (gOnline.phase == OnlinePhase::InGame ||
             gOnline.phase == OnlinePhase::Finished)) {
            state.wc = e.whiteClockMs / 1000.0f;
            state.bc = e.blackClockMs / 1000.0f;
        }
        break;
    case OnlineEventKind::MenuStateReceived:
        // Peer's menu state for the pause-clocks rule. Stored
        // regardless of the rule value; ClocksTickNow only
        // freezes on it under rule On. Reset on generation
        // change / PeerGone, re-reported by the peer after
        // every START/SYNC cycle.
        gOnline.peerInMenu = e.peerInMenu;
        break;
    case OnlineEventKind::PongReceived:
        break;  // liveness timestamp lives in the session
    case OnlineEventKind::SyncReceived: {
        // Full authoritative reconstruction (1C): replay, verify
        // identity + history + terminal semantics, and only then
        // ACK. proposalPending (session-level) clears exactly
        // when the ACK has been successfully queued - the SYNC
        // move list, committed proposal or not, is the truth.
        aiEnabled = false;
        boardFromOnline = true;  // reconstructed board is the
                                 // session's (1D AI safeguard)
        Restart();
        bool okSync = e.syncMoves.size() % 3 == 0 &&
                      e.ply == e.syncMoves.size() / 3;
        for (size_t i = 0; okSync && i + 3 <= e.syncMoves.size(); i += 3) {
            int f = e.syncMoves[i], t = e.syncMoves[i + 1], pr = e.syncMoves[i + 2];
            bool applied = false;
            for (const Move& m : LegalMoves(state, state.wt))
                if (m.from == f && m.to == t && m.promo == pr) { DoMove(m, true, 2); applied = true; break; }
            if (!applied) { okSync = false; break; }
        }
        if (okSync && state.wt != e.syncWhiteToMove) okSync = false;
        // Terminal semantics: each code must reconstruct, or
        // the SYNC is refused whole (no ACK).
        bool legacy = false;
        if (okSync) {
            switch (e.syncTerminal) {
            case 0:
                if (gameOver) okSync = false;  // replay ended, code says live
                break;
            case 1:  // board-derived: replay must itself end it;
                     // a live replay is never ACKed as terminal
                if (!gameOver) okSync = false;
                break;
            case 2:
                if (gameOver) { okSync = false; break; }
                gameOver = true;
                gameResult = "1/2-1/2";
                HintInvalidate();
                SetGameStatus(GS_DRAW_AGREED);
                gameEnd.kind = GameEndKind::DrawAgreement;
                break;
            case 3: case 4: {
                if (gameOver) { okSync = false; break; }
                bool whiteResigned = e.syncTerminal == 3;
                gameOver = true;
                gameResult = whiteResigned ? "0-1" : "1-0";
                HintInvalidate();
                SetGameStatus(GS_RESIGNED);
                gameStatus.payload.side = SideOfWt(whiteResigned);
                gameEnd.kind = GameEndKind::Resignation;
                gameEnd.side = gameStatus.payload.side;
                break;
            }
            case 6:
                legacy = true;  // resigning side unknowable
                break;
            case 7: {
                // A board-derived ending from replay cannot be
                // overwritten by a flag claim (1C fix round):
                // inconsistent snapshots fail closed, no ACK.
                if (gameOver) { okSync = false; break; }
                // Exactly one expired clock; both-zero and
                // both-positive snapshots are ambiguous.
                bool wZero = e.whiteClockMs == 0, bZero = e.blackClockMs == 0;
                if (wZero == bZero) { okSync = false; break; }
                gameOver = true;
                gameResult = wZero ? "0-1" : "1-0";
                HintInvalidate();
                SetGameStatus(GS_FLAG_FALL);
                gameStatus.payload.side = wZero ? Side::Black : Side::White;
                gameEnd.kind = GameEndKind::FlagFall;
                gameEnd.side = gameStatus.payload.side;
                break;
            }
            default:
                okSync = false;  // 5 reserved / out of range
                break;
            }
        }
        state.wc = e.whiteClockMs / 1000.0f;
        state.bc = e.blackClockMs / 1000.0f;
        if (e.syncTerminal == 0) {
            // Role byte -> colour state: 1 = host offered,
            // 2 = joiner offered (1C draw-byte fix).
            bool hostIsWhite = !gOnline.localIsWhite;
            drawOfferPending = e.syncDrawOffer != 0;
            drawOfferByWhite = e.syncDrawOffer == 1 ? hostIsWhite
                               : e.syncDrawOffer == 2 ? !hostIsWhite
                                                      : drawOfferByWhite;
            if (drawOfferPending) {
                SetGameStatus(GS_DRAW_OFFER_OPEN);
                // payload.side is the RESPONDER (the side that
                // did not offer, who may accept): the display
                // string reads "Black/White: D accepts" - the
                // same convention as engine.cpp OfferDraw and
                // the DrawOffered handler above (1C fix round).
                gameStatus.payload.side =
                    SideOfWt(drawOfferByWhite != gOnline.localIsWhite
                                 ? gOnline.localIsWhite
                                 : !gOnline.localIsWhite);
            }
        } else {
            drawOfferPending = false;
        }
        uint8_t id[32], hist[32];
        bool idOk = OnlineStateId(state, int(e.ply), positionHistory, id);
        bool histOk = OnlineHistoryDigest(positionHistory, hist);
        if (legacy) {
            FailLegacyTerminal(sess, nowMs);  // no SYNC_ACK sent
        } else if (okSync && idOk && histOk &&
                   memcmp(id, e.positionId, 32) == 0) {
            // D3 ordering: the ACK enters the same ordered
            // outbound FIFO any later MOVE_PROPOSE uses, so the
            // host necessarily processes ACK before proposal.
            if (!sess->SendSyncAck(e.ply, e.positionId, hist)) {
                FailClosedDesync(sess, nowMs);
                break;
            }
            gOnline.proposalPending = false;
            gOnline.peerGone = false;
            gOnline.peerGoneSinceMs = 0;
            gOnline.reconnecting = false;
            gOnline.peerState = OnlinePeerState::Live;
            gSyncDeadlineMs = 0;
            if (gameOver) {
                // Terminal SYNC acknowledged: Finished+Live,
                // never back to InGame (1D guarantee).
                Snd(2);
                NoteOnlineTerminal();
                SetPhase(OnlinePhase::Finished,
                         OnlineStatus::GameFinished);
            } else {
                SetPhase(OnlinePhase::InGame, OnlineStatus::Connected);
            }
        } else {
            FailClosedDesync(sess, nowMs);  // no SYNC_ACK sent
        }
        glutPostRedisplay();
        break;
    }
    case OnlineEventKind::StartAcked:
        gOnline.sessionLive = true;
        gOnline.peerGone = false;
        gOnline.peerGoneSinceMs = 0;
        gOnline.peerState = OnlinePeerState::Live;
        gSyncDeadlineMs = 0;
        gOnline.status = OnlineStatus::Connected;
        glutPostRedisplay();
        break;
    case OnlineEventKind::SyncAcked:
        // The host's gate opens only here: status, clocks and
        // input were frozen through authentication and SYNC.
        gOnline.sessionLive = true;
        gOnline.peerGone = false;
        gOnline.peerGoneSinceMs = 0;
        gOnline.peerState = OnlinePeerState::Live;
        gSyncDeadlineMs = 0;
        if (gOnline.phase == OnlinePhase::Finished || gameOver) {
            // Terminal SYNC acknowledged (or a live terminal
            // SYNC): Finished+Live, status says finished, not
            // Connected - the game does not revive (1D).
            NoteOnlineTerminal();
            gOnline.phase = OnlinePhase::Finished;
            gOnline.status = OnlineStatus::GameFinished;
        } else {
            if (gOnline.phase == OnlinePhase::PeerGone)
                gOnline.phase = OnlinePhase::InGame;
            gOnline.status = OnlineStatus::Connected;
        }
        glutPostRedisplay();
        break;
    case OnlineEventKind::Closed:
        if (gOnline.role == OnlineRole::Joiner &&
            gOnline.phase == OnlinePhase::Connecting) {
            // Masking-bug fix (brief 2.1/4.2.3): a pre-auth
            // BYE during Connecting is honoured by stage -
            // PreProofClosed before proof transmission,
            // ProofRefused for OB_AUTH after it, HelloStalled
            // otherwise, InvalidHandshakeData/InvalidGreeting
            // for invalid data - never relabelled ConnectFailed
            // by the channel cleanup.
            JoinDiagLanding(OnlineJoinerDiagStatus(e), nowMs, false);
        } else if (gOnline.role == OnlineRole::Joiner &&
                   (gOnline.phase == OnlinePhase::PeerGone ||
                    gOnline.phase == OnlinePhase::Finished) &&
                   gOnline.peerState == OnlinePeerState::Authenticating) {
            // Reconnect handshake ended pre-auth: same stage
            // mapping, reconnectable landing. (An authenticated
            // OB_REJECTED here cannot occur - authentication
            // moves peerState to Syncing first, and that path
            // keeps the Rejected landing below.)
            JoinDiagLanding(OnlineJoinerDiagStatus(e), nowMs, true);
        } else if (e.byeReason == OB_HOST_EXIT &&
            (gOnline.phase == OnlinePhase::InGame ||
             gOnline.phase == OnlinePhase::PeerGone ||
             gOnline.phase == OnlinePhase::Finished)) {
            // Intentional Leave, either direction (1D D4b):
            // BYE/OB_HOST_EXIT is sent by both roles on
            // teardown and the receiver knows its own role, so
            // host-exit vs joiner-exit needs no wire change.
            // Final: retire reconnectability now, preserve the
            // local presentation until this player's Leave.
            // (Pre-1D this branch ignored byeReason in InGame
            // and offered a Reconnect that could never work.)
            RetireAfterRemoteLeave(
                gOnline.role == OnlineRole::Host
                    ? OnlineStatus::PeerLeft
                    : OnlineStatus::HostEnded, nowMs);
        } else if (gOnline.phase == OnlinePhase::InGame ||
                   gOnline.phase == OnlinePhase::Finished) {
            // Cable drop / transport death without BYE (or a
            // protocol BYE): reconnectable, 1C behaviour.
            // Finished stays Finished (EnterPeerGone, 1D).
            EnterPeerGone(gOnline.desynced ? OnlineStatus::Desync
                                           : OnlineStatus::PeerGone,
                          nowMs,
                          gOnline.desynced ? OnlinePeerState::Failed
                                           : OnlinePeerState::Gone);
        } else if (gOnline.phase == OnlinePhase::PeerGone) {
            // A reconnect/sync attempt ended: back to a
            // reconnectable PeerGone with the honest reason.
            OnlineStatus st = gOnline.status == OnlineStatus::LegacySession
                ? OnlineStatus::LegacySession
                : gOnline.desynced ? OnlineStatus::Desync
                : e.byeReason == OB_REJECTED ? OnlineStatus::Rejected
                : e.byeReason == OB_AUTH ? OnlineStatus::AuthFailed
                                              : OnlineStatus::PeerGone;
            EnterPeerGone(st, nowMs,
                          gOnline.desynced ? OnlinePeerState::Failed
                                           : OnlinePeerState::Gone);
        } else if (gOnline.role == OnlineRole::Host && gOnline.phase == OnlinePhase::PeerWaiting) {
            // Pre-game departure: hosting continues for a new
            // joiner; no game existed to finish or leave.
            gOnline.peerState = OnlinePeerState::NoPeer;
            SetPhase(OnlinePhase::Hosting, OnlineStatus::HostingWait);
        } else if (gOnline.role == OnlineRole::Joiner && gOnline.phase == OnlinePhase::WaitingStart) {
            if (e.byeReason == OB_HOST_EXIT &&
                e.diagStage == OnlineDiagStage::FinishAdmission)
                RetireAfterRemoteLeave(OnlineStatus::HostEnded, nowMs);
            else if (e.byeReason == OB_REJECTED &&
                     e.diagStage == OnlineDiagStage::FinishAdmission)
                // Stage 4 admission rejection (brief 4.2.4):
                // authenticated signed OB_REJECTED after a
                // valid FINISH. The manual-reject boundary is
                // stated there: the wire signal is identical,
                // and the wording points at the host's screen.
                JoinDiagLanding(OnlineStatus::SlotBusy, nowMs, false);
            else
                JoinDiagLanding(gOnline.desynced
                                    ? OnlineStatus::Desync
                                    : OnlineStatus::HostEnded,
                                nowMs, false);
        }
        break;
    default:
        break;
    }
}

static uint32_t PeerIp(OnlineSock s) {
    sockaddr_in addr{};
#ifdef _WIN32
    int len = sizeof addr;
#else
    socklen_t len = sizeof addr;
#endif
    if (getpeername(s, (sockaddr*)&addr, &len) != 0) return 0;
    return addr.sin_addr.s_addr;
}

// Is the current peer generation provably stale? Only a valid
// PONG answering our PING proves the return path (1C); a
// successful local send, or arbitrary inbound traffic, does
// not. Before the first PONG, the authentication time is the
// baseline.
static bool PeerStale(uint64_t nowMs) {
    if (!gPeer) return true;
    uint64_t last = gPeer->LastPongMs();
    if (last == 0) last = gPeerSinceMs;
    return last != 0 && nowMs > last && nowMs - last > kStalePeerMs;
}

// Service the current peer channel: pump the socket and
// process its authenticated events. OnlinePoll calls this
// BEFORE any stale-peer, replacement or deadline decision
// (1C fix round): a valid PONG (or SYNC_ACK) already waiting
// in the receive buffer must be read before the threshold
// that would destroy the peer for not having sent it.
// Drain the peer session's events and run closed-session
// cleanup. Factored so seam S6 (deterministic single-Feed
// injection) runs exactly this code after its Feed.
static void DrainPeerEventsAndCleanup(OnlineSession* sess, uint64_t gen,
                                      bool alive, uint64_t nowMs) {
    // Capture handshake stage before any handler/destroy: a
    // transport death with no event is classified from the
    // session's recorded stage (brief 4.2.3).
    bool challengeValid = sess->ChallengeValid();
    for (auto& e : sess->DrainEvents()) HandlePeerEvent(sess, gen, e, nowMs);
    if (gPeer != sess) {
        // an event handler replaced the peer; skip cleanup
        // for the new session
        return;
    }
    if (alive && !sess->IsClosed()) return;
    DestroyPeer();
    if (gOnline.role == OnlineRole::Joiner &&
        gOnline.phase == OnlinePhase::Connecting) {
        // No handler landing happened (a handler landing moves
        // the phase to Failed, so it is preserved above):
        // transport death before a valid greeting is NoHello,
        // after one HelloStalled. Never ConnectFailed.
        JoinDiagLanding(challengeValid ? OnlineStatus::HelloStalled
                                       : OnlineStatus::NoHello,
                        nowMs, false);
    } else if (gOnline.role == OnlineRole::Joiner &&
               (gOnline.phase == OnlinePhase::PeerGone ||
                gOnline.phase == OnlinePhase::Finished) &&
               gOnline.peerState == OnlinePeerState::Authenticating &&
               gOnline.status == OnlineStatus::Reconnecting) {
        // Reconnect handshake transport death, same stage rule.
        // A handler-set diagnostic status (status already
        // changed from Reconnecting) is preserved below instead.
        JoinDiagLanding(challengeValid ? OnlineStatus::HelloStalled
                                       : OnlineStatus::NoHello,
                        nowMs, true);
    } else if (gOnline.phase == OnlinePhase::InGame ||
               gOnline.phase == OnlinePhase::PeerGone ||
               gOnline.phase == OnlinePhase::Finished) {
        // Preserve the specific status the event handler
        // set (Desync/Legacy/diagnostic/HostEnded/
        // PeerLeft/...); a bare transport drop is plain
        // PeerGone. Finished stays Finished (1D).
        OnlineStatus st = gOnline.status;
        if (st == OnlineStatus::Connected ||
            st == OnlineStatus::Syncing ||
            st == OnlineStatus::Reconnecting ||
            st == OnlineStatus::GameFinished)
            st = OnlineStatus::PeerGone;
        EnterPeerGone(st, nowMs,
                      gOnline.desynced ? OnlinePeerState::Failed
                                       : OnlinePeerState::Gone);
    } else if (gOnline.role == OnlineRole::Host && gOnline.phase == OnlinePhase::PeerWaiting) {
        gOnline.peerState = OnlinePeerState::NoPeer;
        SetPhase(OnlinePhase::Hosting, OnlineStatus::HostingWait);
    } else if (gOnline.role == OnlineRole::Joiner && gOnline.phase == OnlinePhase::WaitingStart) {
        // Handler-set SlotBusy/HostEnded landings already moved
        // the phase to Failed and are preserved; this is the
        // bare transport-death path only (brief 4.2.4
        // same-batch ordering).
        JoinDiagLanding(gOnline.desynced ? OnlineStatus::Desync
                                         : OnlineStatus::HostEnded,
                        nowMs, false);
    }
}

static void ServicePeerChannel(uint64_t nowMs) {
    if (gPeer && gPeerChan) {
        OnlineSession* sess = gPeer;
        uint64_t gen = gPeerGen;
        if (gOnline.role == OnlineRole::Host &&
            (gOnline.phase == OnlinePhase::InGame ||
             gOnline.phase == OnlinePhase::Finished))
            sess->SetClockSnapshot(uint32_t(state.wc * 1000.0f), uint32_t(state.bc * 1000.0f));
        bool alive = gPeerChan->Pump(nowMs, 0);
        DrainPeerEventsAndCleanup(sess, gen, alive, nowMs);
        // Menu-state sync (pause-clocks rule): report the local
        // menu state edge-triggered, and once per generation
        // unconditionally (gMenuSentValid reset on generation
        // change / PeerGone), so after START and after every
        // reconnect SYNC both sides hold the other's current
        // state. Sent regardless of the rule value: the rule
        // is the host's, fixed at START, and reporting always
        // keeps the state correct if it ever becomes
        // changeable; receivers under rule Off simply never
        // freeze on it. A refused send (pre-START) does not
        // latch the tracker - the next poll retries.
        if (gPeer == sess && alive && !sess->IsClosed() &&
            gOnline.phase == OnlinePhase::InGame && !gOnline.peerGone) {
            bool inMenu = LocalMenuOpen();
            if ((!gMenuSentValid || inMenu != gMenuSentState) &&
                sess->SendMenuState(inMenu)) {
                gMenuSentValid = true;
                gMenuSentState = inMenu;
                // One nonblocking Pump hands the queued frame
                // to the socket this tick. Flush(nowMs, 0)
                // here was a no-op: Flush returns at once when
                // its budget is zero and the outbox nonempty,
                // so the frame waited for the next tick's Pump
                // (ChatGPT bug hunt, 25 Dec 2026).
                gPeerChan->Pump(nowMs, 0);
            }
        }
        if (gPeer == sess && alive && !sess->IsClosed() &&
            (gOnline.phase == OnlinePhase::InGame ||
             gOnline.phase == OnlinePhase::Finished ||
             gOnline.phase == OnlinePhase::PeerWaiting ||
             gOnline.phase == OnlinePhase::WaitingStart ||
             gOnline.peerState == OnlinePeerState::Syncing) &&
            nowMs - gLastPingMs >= kPingCadenceMs) {
            // PINGs also flow while waiting for Start (13 Dec
            // 2026): the pre-game wait is heartbeat-guarded on
            // both sides, so the host must ping too - its
            // peerState is Live in PeerWaiting, which the old
            // condition never pinged from.
            gLastPingMs = nowMs;
            gPeer->SendPing(++gPingCorr);
        }
    }
}

#ifdef STAUNTON_ONLINE_TESTING
// Seam S6 (brief section 6): deterministic receive injection.
int OnlineTestFeedJoinerSpan(const std::vector<uint8_t>& bytes) {
    if (!gPeer) return 0;
    OnlineSession* sess = gPeer;
    uint64_t gen = gPeerGen;
    bool alive = sess->Feed(bytes, gNowMs);  // exactly one Feed()
    DrainPeerEventsAndCleanup(sess, gen, alive, gNowMs);
    return 1;
}
#endif

void OnlinePoll(uint64_t nowMs) {
    if (!gNetReady) return;
    gNowMs = nowMs;
    // Finite-lease renewal only while this host session owns
    // its listener; pending-cleanup removal retries while no
    // session is live (Batch 1A fix round).
    bool entitled = gOnline.role == OnlineRole::Host &&
                    gListener != OnlineInvalidSock();
    upnp::RenewMappingIfDue(nowMs, entitled);
    if (!entitled) upnp::RetryPendingRemoval(nowMs);
    if (upnp::ConsumeMappingRestored()) {
        gOnline.fwdLost = false;
        gOnline.upnpOk = true;
    }
    if (upnp::ConsumeMappingLost()) {
        // Automatic forwarding is no longer verified: say so
        // on the Host page instead of only on stderr.
        gOnline.upnpOk = false;
        gOnline.fwdLost = true;
        if (gOnline.phase == OnlinePhase::Hosting ||
            gOnline.phase == OnlinePhase::PeerWaiting)
            SetPhase(gOnline.phase, OnlineStatus::UpnpFailed);
    }
    // Connect machine before the peer channel (brief 4.3.2):
    // a completing attempt creates the peer whose buffered
    // bytes this same poll then services.
    ServiceConnectMachine(nowMs);
    // Current peer first (1C fix round): its buffered PONG /
    // ACK is evidence in every decision below - replacement
    // eligibility, handshake/SYNC deadlines, heartbeat stale.
    ServicePeerChannel(nowMs);
    // Host pre-game stale retirement (13 Dec 2026 fix round):
    // a PeerWaiting peer whose heartbeat is provably stale is
    // retired BEFORE pending candidates are processed, so a
    // fresh joiner completing authentication on this same poll
    // sees the freed slot instead of an OB_REJECTED against a
    // peer that is already gone. ServicePeerChannel above has
    // already read any buffered PONG, so liveness evidence is
    // current. In-game replacement rules below are unchanged.
    if (gPeer && gOnline.role == OnlineRole::Host &&
        gOnline.phase == OnlinePhase::PeerWaiting &&
        PeerStale(nowMs)) {
        DestroyPeer();
        gOnline.peerState = OnlinePeerState::NoPeer;
        SetPhase(OnlinePhase::Hosting, OnlineStatus::HostingWait);
    }
    // Terminal routes that settle outside the manager (flag
    // fall in the UI tick, engine draw-acceptance) enter
    // Finished here, next poll - unless this generation failed
    // closed, whose board is not authoritative (1D).
    if (gameOver && gOnline.peerState != OnlinePeerState::Failed &&
        !gOnline.desynced)
        NoteOnlineTerminal();
    // --- host: accept + service pending connections ---
    if (gOnline.role == OnlineRole::Host && gListener != OnlineInvalidSock()) {
        for (int guard = 0; guard < 8; guard++) {
            // Always accept (within caps): a reconnect candidate
            // must be able to authenticate even while a half-open
            // peer still occupies the slot - replacement is
            // decided on authentication, by peer state (1C D4).
            OnlineSock c = OnlineAccept(gListener, 0);
            if (c == OnlineInvalidSock()) break;
            uint32_t ip = PeerIp(c);
            gAttempts.push_back({ip, nowMs});
            int recent = 0;
            for (auto& a : gAttempts) if (a.ip == ip && nowMs - a.ms < 60000) recent++;
            // Split classified drops (brief 4.7): rate limit
            // 10/min/IP (the 11th in the rolling window) and
            // the 4-pending cap are named separately; if both
            // bind, the rate limit is the actionable one. Both
            // stay silent on the wire (no BYE to floods).
            if (recent > 10) {
                RecordHostAttemptUnlatched(
                    OnlineHostAttemptClass::HostRateLimited);
                OnlineCloseSock(c);
                continue;
            }
            if ((int)gPending.size() >= 4) {
                RecordHostAttemptUnlatched(
                    OnlineHostAttemptClass::HostPendingCap);
                OnlineCloseSock(c);
                continue;
            }
            auto* sess = new OnlineSession(true, gSecret, gSid, GameRng, "Host");
            auto* chan = new OnlineChannel{c, sess, {}};
            sess->BeginHost();
            gPending.push_back({c, sess, chan, nowMs, ip, gNextGen++, false});
        }
        for (size_t i = 0; i < gPending.size();) {
            Pending& p = gPending[i];
            bool alive = p.chan->Pump(nowMs, 0);
            bool promoted = false;
            // Drain ALL events (brief 4.4.4): classify the
            // first terminal outcome exactly once (latch), then
            // the existing promotion/destruction logic runs
            // unchanged. Classification happens before
            // DestroyPending in the same iteration, so a
            // BeginHost RNG failure queued before the pending
            // record was pushed is still captured.
            for (auto& e : p.sess->DrainEvents()) {
                if (e.kind != OnlineEventKind::Authenticated) {
                    if (e.kind == OnlineEventKind::AuthFailed ||
                        e.kind == OnlineEventKind::Closed)
                        RecordHostAttempt(OnlineHostDiagClass(e),
                                          p.classified);
                    continue;
                }
                // Replacement state machine (1C D4). The first
                // eligible candidate promoted for SYNC wins; a
                // syncing/authenticating peer is never displaced,
                // a live peer only when provably stale, a gone/
                // failed peer freely. Fresh joiners never enter
                // a started game.
                bool inGame = gOnline.phase == OnlinePhase::InGame ||
                              gOnline.phase == OnlinePhase::PeerGone ||
                              gOnline.phase == OnlinePhase::Finished;
                bool eligible = false;
                if (!gPeer) eligible = true;
                else if (inGame && e.peerLastPly != 0xFFFFFFFFu) {
                    if (gOnline.peerState == OnlinePeerState::Gone ||
                        gOnline.peerState == OnlinePeerState::Failed)
                        eligible = true;
                    else if (gOnline.peerState == OnlinePeerState::Live &&
                             PeerStale(nowMs))
                        eligible = true;
                }
                if (eligible) {
                    if (gPeer) DestroyPeer();  // stale generation:
                    // its queued events die with its token
                    gPeer = p.sess;
                    gPeerChan = p.chan;
                    gPeerGen = p.gen;
                    gPending.erase(gPending.begin() + i);
                    promoted = true;
                    HandlePeerEvent(gPeer, gPeerGen, e, nowMs);
                } else {
                    // Automatic admission rejection (brief
                    // 4.4.4 recording point 1): record
                    // HostSlotBusy against this pending record's
                    // latch at the decision, BEFORE SendBye /
                    // flush / destruction - the session's local
                    // Closed event may never be drained.
                    RecordHostAttempt(
                        OnlineHostAttemptClass::HostSlotBusy,
                        p.classified);
                    p.sess->SendBye(OB_REJECTED);
                    if (p.chan) p.chan->Flush(nowMs, 100);
                }
                break;  // promotion semantics (brief 8.8): one
                        // Authenticated decision per pending/poll
            }
            if (promoted) continue;
            bool expired = nowMs - p.acceptedMs > kHandshakeTimeoutMs;
            if (!alive || expired || p.sess->IsClosed()) {
                // Manager-side outcome: expiry or transport
                // death with no terminal event classified yet.
                RecordHostAttempt(
                    OnlineHostAttemptClass::HostAttemptDied,
                    p.classified);
                DestroyPending(p);
                gPending.erase(gPending.begin() + i);
                continue;
            }
            i++;
        }
        // prune old attempts
        gAttempts.erase(std::remove_if(gAttempts.begin(), gAttempts.end(),
                                       [&](const Attempt& a) { return nowMs - a.ms >= 60000; }),
                        gAttempts.end());
    }
    // --- deadlines: handshake, reconnect attempt, SYNC cycle ---
    // Each expiry poisons only that generation and returns both
    // sides to a reconnectable state - never a half-live game.
    if (gPeer && gOnline.role == OnlineRole::Joiner &&
        gAttemptStartMs != 0 && nowMs > gAttemptStartMs &&
        gOnline.peerState == OnlinePeerState::Authenticating) {
        // Stage deadlines from TCP success (brief 4.2.2/4.3.3):
        // 5 s for a valid CHALLENGE to be processed (silence or
        // a partial frame at expiry is NoHello), then the
        // remainder of the 10 s handshake deadline governs the
        // queued/transmitted-proof interval (HelloStalled).
        uint64_t elapsed = nowMs - gAttemptStartMs;
        bool greetingExpired = !gPeer->ChallengeValid() &&
                               elapsed >= 5000;
        bool handshakeExpired = elapsed >= kHandshakeTimeoutMs;
        if (greetingExpired || handshakeExpired) {
            bool wasReconnect = gOnline.phase == OnlinePhase::PeerGone ||
                                gOnline.phase == OnlinePhase::Finished;
            OnlineStatus st = gPeer->ChallengeValid()
                ? OnlineStatus::HelloStalled
                : OnlineStatus::NoHello;
            DestroyPeer();
            JoinDiagLanding(st, nowMs, wasReconnect);
        }
    }
    if (gPeer && gSyncDeadlineMs != 0 && nowMs > gSyncDeadlineMs &&
        gOnline.peerState == OnlinePeerState::Syncing) {
        // SYNC/ACK (or START_ACK) never completed. Host: back to
        // PeerGone awaiting a fresh reconnect. Joiner: same.
        // A terminal SYNC to a live peer timing out likewise
        // returns to PeerGone; gEndSent clears so the terminal
        // state is re-carried by the next SYNC.
        DestroyPeer();
        gEndSent = false;
        if (gOnline.phase == OnlinePhase::InGame ||
            gOnline.phase == OnlinePhase::PeerGone ||
            gOnline.phase == OnlinePhase::Finished)
            // Finished+Gone; terminal re-carried next SYNC (1D)
            EnterPeerGone(OnlineStatus::PeerGone, nowMs);
        else if (gOnline.role == OnlineRole::Host)
            SetPhase(OnlinePhase::Hosting, OnlineStatus::HostingWait);
        else
            SetPhase(OnlinePhase::Failed, OnlineStatus::HostEnded);
    }
    // --- heartbeat: missed PONGs declare the peer gone ---
    if (gPeer && gOnline.peerState == OnlinePeerState::Live &&
        (gOnline.phase == OnlinePhase::InGame ||
         gOnline.phase == OnlinePhase::Finished) && PeerStale(nowMs)) {
        DestroyPeer();
        EnterPeerGone(OnlineStatus::PeerGone, nowMs);
    }
    // Pre-game heartbeat guard, joiner side (13 Dec 2026):
    // the wait for Start has no deadline, so staleness is
    // the only exit besides Start, Leave or a transport
    // drop. A joiner whose host vanished ends
    // Failed/HostEnded (the same landing as a pre-game
    // transport drop). The host-side PeerWaiting retirement
    // runs earlier in this poll, before pending candidates
    // are processed (see above).
    if (gPeer && gOnline.role == OnlineRole::Joiner &&
        gOnline.phase == OnlinePhase::WaitingStart &&
        PeerStale(nowMs)) {
        DestroyPeer();
        SetPhase(OnlinePhase::Failed,
                 gOnline.desynced ? OnlineStatus::Desync
                                  : OnlineStatus::HostEnded);
    }
    SendTerminalSyncIfNeeded(nowMs);
}

// ------------------------------------------------------------------
// Clipboard
bool OnlineClipboardSet(const std::string& text) {
#ifdef _WIN32
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
    if (!h) { CloseClipboard(); return false; }
    memcpy(GlobalLock(h), text.c_str(), text.size() + 1);
    GlobalUnlock(h);
    bool ok = SetClipboardData(CF_TEXT, h) != nullptr;
    CloseClipboard();
    return ok;
#else
    (void)text;
    return false;
#endif
}
bool OnlineClipboardGet(std::string& out) {
#ifdef _WIN32
    if (!OpenClipboard(nullptr)) return false;
    HANDLE h = GetClipboardData(CF_TEXT);
    bool ok = false;
    if (h) {
        const char* p = (const char*)GlobalLock(h);
        if (p) { out = p; GlobalUnlock(h); ok = true; }
    }
    CloseClipboard();
    return ok;
#else
    (void)out;
    return false;
#endif
}

#ifdef STAUNTON_ONLINE_TESTING
void OnlineTestDropConnection() {
    if (gPeerChan) OnlineCloseSock(gPeerChan->sock);
    DestroyPeer();
    if (gOnline.phase == OnlinePhase::InGame ||
        gOnline.phase == OnlinePhase::PeerGone ||
        gOnline.phase == OnlinePhase::Finished)
        EnterPeerGone(OnlineStatus::PeerGone,
                      gNowMs ? gNowMs
                             : uint64_t(glutGet(GLUT_ELAPSED_TIME)));
}

void OnlineTestInjectStaleEvent() {
    if (!gPeer) return;
    OnlineEvent e;
    e.kind = OnlineEventKind::Closed;
    e.byeReason = OB_PROTOCOL;
    // Stamped with a generation that is not current, exactly as
    // a replaced connection's queued event would arrive.
    HandlePeerEvent(gPeer, gPeerGen + 1000000, e, gNowMs);
}

// Retained-event generation test (1C fix round; 1D seam
// cleanup per ChatGPT): retain ONLY (generation, event) - no
// session pointer is stored, so nothing dangles and no
// allocator address reuse is in play. Delivery passes the
// CURRENT session with the RETAINED generation, so the
// handler's generation comparison itself - not a null or
// stale-pointer check - is what discards it whole. (Mutation
// evidence in the 1D packet: delivering with the current
// generation instead produces the Closed effect.)
static uint64_t gRetainedGen = 0;
static bool gRetainedHeld = false;
static OnlineEvent gRetainedEvent;
void OnlineTestRetainPeerEvent() {
    gRetainedGen = gPeerGen;
    gRetainedHeld = gPeer != nullptr;
    gRetainedEvent = OnlineEvent{};
    gRetainedEvent.kind = OnlineEventKind::Closed;
    gRetainedEvent.byeReason = OB_PROTOCOL;
}
void OnlineTestDeliverRetainedPeerEvent() {
    if (!gRetainedHeld || !gPeer) return;
    HandlePeerEvent(gPeer, gRetainedGen, gRetainedEvent, gNowMs);
    gRetainedHeld = false;
    gRetainedGen = 0;
}
#endif  // STAUNTON_ONLINE_TESTING
