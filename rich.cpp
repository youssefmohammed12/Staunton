// Staunton - rich.cpp (split from the single-file build in v1.23)
#include "Staunton.h"

// v1.37.1: the Code::Blocks MinGW headers stop at GL_TEXTURE4 - guard the
// unit-5 token the same way v1.29.1 guarded the tex-env tokens (a clean
// cross-compile here does not prove his build; his headers are older)
#ifndef GL_TEXTURE5
#define GL_TEXTURE5 0x84C5
#endif
#ifndef GL_TEXTURE7
#define GL_TEXTURE7 0x84C7
#endif
#ifndef GL_TEXTURE6
#define GL_TEXTURE6 0x84C6
#endif
#ifndef GL_TEXTURE8
#define GL_TEXTURE8 0x84C8
#endif

// -------------------- Rich renderer (v1.20) --------------------
// An opt-in GLSL path for the 3D world: per-pixel lighting, normal
// mapping (derivative cotangent frame - no tangents needed), and
// AO / roughness / metalness from the ARM maps Poly Haven ships.
// Geometry, display lists and draw order are untouched; the shader
// only changes how light is computed. Classic stays the default and
// the fallback: if the program fails to build, Rich silently does
// nothing. Colour semantics mirror the fixed pipeline (glColor is
// the material colour, COLOR_MATERIAL style; texture modulates).
static PFNCREATESHADER pCreateShader = 0;
static PFNSHADERSOURCE pShaderSource = 0;
static PFNCOMPILESHADER pCompileShader = 0;
static PFNGETSHADERIV pGetShaderiv = 0;
static PFNGETSHADERINFOLOG pGetShaderInfoLog = 0;
static PFNCREATEPROGRAM pCreateProgram = 0;
static PFNATTACHSHADER pAttachShader = 0;
static PFNLINKPROGRAM pLinkProgram = 0;
static PFNGETPROGRAMIV pGetProgramiv = 0;
static PFNUSEPROGRAM pUseProgram = 0;
static PFNGETUNIFORMLOC pGetUniformLocation = 0;
static PFNUNIFORM1I pUniform1i = 0;
static PFNUNIFORM1F pUniform1f = 0;
static PFNUNIFORM2F pUniform2f = 0;
static PFNUNIFORM3F pUniform3f = 0;
static PFNUNIFORMMATRIX3FV pUniformMatrix3fv = 0;
static PFNUNIFORMMATRIX4FV pUniformMatrix4fv = 0;
PFNACTIVETEX pActiveTexture = 0;

static GLuint richProg = 0;
static bool richOK = false;
static GLint uLocTex = -1, uLocNor = -1, uLocArm = -1, uLocFlat = -1,
             uLocFog = -1, uLocUp = -1, uLocLampDir = -1, uLocNorStr = -1,
             uLocEnvMap = -1, uLocEnvIrr = -1, uLocEnvOK = -1, uLocLampW = -1,
             uLocMatte = -1, uLocHasNor = -1, uLocExpo = -1,
             uLocAmb = -1, uLocRough = -1, uLocEnvAmt = -1,
             uLocAtten = -1, uLocEnvScale = -1,
             uLocViewRot = -1, uLocViewT = -1,
             uLocShadowMap = -1, uLocShadow = -1, uLocShTexel = -1, uLocShadowMat = -1,
             uLocShBiasW = -1, uLocShPen = -1, uLocShBlend = -1, uLocShGate = -1,
             uLocShadowMap2 = -1, uLocShadow2 = -1, uLocShadowMat2 = -1, uLocShBiasW2 = -1, uLocShPen2 = -1,
             uLocDepthMap = -1, uLocDepthMap2 = -1, uLocShPcss = -1, uLocShDepth = -1, uLocShLight = -1, uLocShHalf = -1, uLocShCorr = -1, uLocShCorr2 = -1, uLocShLightDist = -1;
GLuint richWhiteTex = 0, richFlatNorTex = 0, richDefArmTex = 0;
static GLuint richEnvTex = 0, richEnvIrrTex = 0;

static const char* RICH_VS =
    "#version 120\n"
    "uniform mat3 uViewInvRot; uniform vec3 uViewT; uniform mat4 uShadowMat; uniform float uShBiasW; uniform mat4 uShadowMat2; uniform float uShBiasW2;\n"
    "varying vec3 vN; varying vec3 vEyePos; varying vec2 vUv;\n"
    "varying vec4 vColor; varying float vFogDepth;\n"
    "varying vec3 vWorldN; varying vec3 vWorldPos;\n"
    "varying vec4 vShCoord;\n"
    "varying vec4 vShCoord2;\n"
    "void main() {\n"
    "    vec4 mv = gl_ModelViewMatrix * gl_Vertex;\n"
    "    vEyePos = mv.xyz; vFogDepth = -mv.z;\n"
    "    vN = gl_NormalMatrix * gl_Normal;\n"
    "    vWorldN = uViewInvRot * vN;\n"
    "    vWorldPos = uViewInvRot * (mv.xyz - uViewT);\n"
    "    vec3 nrmW = normalize(vWorldN);\n"
    "    vec3 lwPos = uViewInvRot * (gl_LightSource[0].position.xyz - uViewT);\n"
    "    float slope = 1.2 + 3.5 * (1.0 - abs(dot(nrmW, normalize(lwPos - vWorldPos))));\n"
    "    vShCoord = uShadowMat * vec4(vWorldPos + nrmW * (uShBiasW * slope), 1.0);\n"
    "    vShCoord2 = uShadowMat2 * vec4(vWorldPos + nrmW * (uShBiasW2 * slope), 1.0);\n"
    "    vUv = gl_MultiTexCoord0.xy;\n"
    "    vColor = gl_Color;\n"
    "    gl_Position = gl_ProjectionMatrix * mv;\n"
    "}\n";

static const char* RICH_FS =
    "#version 120\n"
    "uniform sampler2D uTex; uniform sampler2D uNor; uniform sampler2D uArm;\n"
    "uniform sampler2D uEnvMap; uniform sampler2D uEnvIrr;\n"
    "uniform sampler2DShadow uShadowMap; uniform float uShadow; uniform vec2 uShTexel; uniform float uShPen; uniform sampler2DShadow uShadowMap2; uniform float uShadow2; uniform float uShPen2; uniform vec2 uShBlend; uniform vec2 uShGate; uniform sampler2D uDepthMap; uniform sampler2D uDepthMap2; uniform float uShPcss; uniform vec2 uShDepth; uniform vec2 uShLight; uniform vec2 uShHalf; uniform vec2 uShCorr; uniform vec2 uShCorr2; uniform float uShLightDist;\n"
    "uniform float uFlat; uniform float uFogOn; uniform float uNorStrength;\n"
    "uniform float uMatte; uniform float uHasNor; uniform float uExpo;\n"
    "uniform float uAmb; uniform float uRough; uniform float uEnvAmt;\n"
    "uniform float uAtten; uniform float uEnvScale;\n"
    "uniform float uEnvOK;\n"
    "uniform vec3 uUpEye; uniform vec3 uLampDirEye; uniform vec3 uLampDirW;\n"
    "varying vec3 vN; varying vec3 vEyePos; varying vec2 vUv;\n"
    "varying vec4 vColor; varying float vFogDepth;\n"
    "varying vec3 vWorldN; varying vec3 vWorldPos;\n"
    "varying vec4 vShCoord;\n"
    "varying vec4 vShCoord2;\n"
    "vec3 PerturbNormal(vec3 N, vec3 p, vec2 uv, vec3 mapN) {\n"
    "    vec3 q0 = dFdx(p); vec3 q1 = dFdy(p);\n"
    "    vec2 st0 = dFdx(uv); vec2 st1 = dFdy(uv);\n"
    "    if (dot(st0, st0) + dot(st1, st1) < 1e-10) return N;\n"
    "    vec3 S = normalize(q0 * st1.t - q1 * st0.t);\n"
    "    vec3 T = normalize(-q0 * st1.s + q1 * st0.s);\n"
    "    return normalize(mat3(S, T, N) * mapN);\n"
    "}\n"
    "vec3 EnvColor(vec3 R) {\n"
    "    float up = dot(R, uUpEye) * 0.5 + 0.5;\n"
    "    vec3 c = mix(vec3(0.10, 0.075, 0.055), vec3(0.40, 0.35, 0.28), pow(clamp(up, 0.0, 1.0), 1.4));\n"
    "    float lobe = pow(max(dot(R, uLampDirEye), 0.0), 18.0);\n"
    "    return c + vec3(1.0, 0.85, 0.60) * lobe * 0.9;\n"
    "}\n"
    "vec2 EnvUV(vec3 d) {\n"
    "    return vec2(atan(d.z, d.x) * 0.15915494 + 0.5,\n"
    "                acos(clamp(d.y, -1.0, 1.0)) * 0.31830989);\n"
    "}\n"
    "vec3 EnvReflect(vec3 wR, vec3 Reye, float rough) {\n"
    "    if (uEnvOK < 0.5) return EnvColor(Reye);\n"
    "    float er = rough * 0.7 + 0.3;\n"
    "    vec3 c = texture2D(uEnvMap, EnvUV(normalize(wR)), er * er * 6.0).rgb;\n"
    "    vec3 e = pow(c, vec3(2.2)) * 1.6;\n"
    "    float lobe = pow(max(dot(normalize(wR), uLampDirW), 0.0), 24.0);\n"
    "    return e + vec3(1.0, 0.85, 0.60) * lobe * 1.2;\n"
    "}\n"
    "vec3 ACES(vec3 x) {\n"
    "    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);\n"
    "}\n"
    "void main() {\n"
    "    vec4 outCol;\n"
    "    if (uFlat > 0.5) {\n"
    "        outCol = vColor;\n"
    "        if (uFogOn > 0.5) {\n"
    "            float f = 1.0 - exp(-gl_Fog.density * gl_Fog.density * vFogDepth * vFogDepth);\n"
    "            outCol.rgb = mix(outCol.rgb, gl_Fog.color.rgb, clamp(f, 0.0, 1.0));\n"
    "        }\n"
    "    } else {\n"
    "        vec3 N = normalize(vN);\n"
    "        vec3 mapN = texture2D(uNor, vUv).rgb * 2.0 - 1.0;\n"
    "        mapN.xy *= uNorStrength;\n"
    "        if (uHasNor > 0.5 && dot(mapN, mapN) > 0.001) N = PerturbNormal(N, vEyePos, vUv, normalize(mapN));\n"
    "        vec4 arm = texture2D(uArm, vUv);\n"
    "        float ao = mix(0.35, 1.0, arm.r);\n"
    "        float rough = uMatte > 0.5 ? 0.92 : (uRough >= 0.0 ? uRough : clamp(arm.g, 0.05, 1.0));\n"
    "        float metal = arm.b;\n"
    "        vec3 alb = pow(texture2D(uTex, vUv).rgb * vColor.rgb, vec3(2.2));\n"
    "        vec3 V = normalize(-vEyePos);\n"
    "        vec3 Lp = gl_LightSource[0].position.xyz;\n"
    "        vec3 Lv = Lp - vEyePos;\n"
    "        float ld = length(Lv);\n"
    "        vec3 L = Lv / max(ld, 0.001);\n"
    "        float att0 = 1.0 / (1.0 + uAtten * ld);\n"
    "        vec3 H = normalize(L + V);\n"
    "        float ndl = max(dot(N, L), 0.0);\n"
    "        vec3 wN = normalize(vWorldN);\n"
    "        vec3 wV = normalize(-vWorldPos);\n"
    "        vec3 wR = reflect(-wV, wN);\n"
    "        vec3 diff0 = pow(gl_LightSource[0].diffuse.rgb, vec3(2.2));\n"
    "        vec3 amb = pow(gl_LightSource[0].ambient.rgb, vec3(2.2)) * uAmb + diff0 * 0.12;\n"
    "        vec3 col = alb * amb * ao;\n"
        "        float shf = 1.0;\n"
    "        if (uShadow > 0.5 && vShCoord.w > 0.0) {\n"
    "            vec2 pk[12];\n"
    "            pk[0] = vec2(-0.94, -0.40); pk[1] = vec2(0.94, 0.40); pk[2] = vec2(-0.66, 0.54); pk[3] = vec2(0.66, -0.54);\n"
    "            pk[4] = vec2(-0.28, -0.83); pk[5] = vec2(0.28, 0.83); pk[6] = vec2(-0.10, 0.42); pk[7] = vec2(0.10, -0.42);\n"
    "            pk[8] = vec2(-0.55, -0.11); pk[9] = vec2(0.55, 0.11); pk[10] = vec2(-0.87, 0.29); pk[11] = vec2(0.87, -0.29);\n"
    "            vec4 shC = vec4(vShCoord.xy + uShCorr * vShCoord.w, vShCoord.z, vShCoord.w);\n"
    "            float wb = (uShadow2 > 0.5 && vShCoord2.w > 0.0) ? 1.0 - smoothstep(uShBlend.x, uShBlend.y, length(vWorldPos.xz)) : 0.0; // v1.48 (S5): the blend weight first - where it saturates (wb == 1, the whole board and room interior) the mix below discards the wide result entirely, so the wide cascade is not evaluated there\n"
    "            if (uShPcss > 0.5 && wb < 1.0) {\n"
    "                vec2 buv = shC.xy / shC.w;\n"
    "                float rd = shC.z / shC.w;\n"
    "                float distR = uShDepth.x + rd * uShDepth.y - uShLightDist;\n"
    "                float lightDiam = (uShLight.y > 0.5) ? uShLight.x * distR * 2.0 : uShLight.x * 2.0;\n"
    "                vec2 sUv = vec2(clamp(lightDiam * 0.5, 0.05, 4.0) / (2.0 * uShHalf.x));\n"
    "                float bsum = 0.0; float bcnt = 0.0;\n"
    "                for (int ti = 0; ti < 12; ti++) {\n"
    "                    float bd = texture2D(uDepthMap, buv + pk[ti] * sUv).r;\n"
    "                    if (bd < rd - 0.0008) { bsum += bd; bcnt += 1.0; }\n"
    "                }\n"
    "                if (bcnt > 0.5) {\n"
    "                    float distB = uShDepth.x + (bsum / bcnt) * uShDepth.y - uShLightDist;\n"
    "                    float penW = (uShLight.y > 0.5) ? uShLight.x * (distR - distB) : lightDiam * (distR - distB) / max(distB, 0.25);\n"
    "                    vec2 pUv = vec2(max(clamp(penW, 0.0, 3.0) / (2.0 * uShHalf.x), uShTexel.x * 0.75));\n"
    "                    float ssum = 0.0;\n"
    "                    for (int ti = 0; ti < 12; ti++)\n"
    "                        ssum += vec4(shadow2DProj(uShadowMap, vec4(shC.xy + pk[ti] * pUv * shC.w, shC.z, shC.w))).r;\n"
    "                    shf = ssum / 12.0;\n"
    "                } else shf = 1.0;\n"
    "            } else if (wb < 1.0) {\n"
    "                float gap = 0.12;\n"
    "                float probes[5];\n"
    "                probes[0] = 0.004; probes[1] = 0.012; probes[2] = 0.025; probes[3] = 0.05; probes[4] = 0.09;\n"
    "                for (int pi = 0; pi < 5; pi++) {\n"
    "                    float pr = vec4(shadow2DProj(uShadowMap, vec4(shC.xy, shC.z - probes[pi] * shC.w, shC.w))).r;\n"
    "                    if (pr > 0.5) { gap = probes[pi]; break; }\n"
    "                }\n"
    "                float pen = clamp(gap * uShPen, 1.0, 9.0);\n"
    "                float ssum = 0.0;\n"
    "                for (int ti = 0; ti < 12; ti++)\n"
    "                    ssum += vec4(shadow2DProj(uShadowMap, vec4(shC.xy + pk[ti] * uShTexel * pen * shC.w, shC.z, shC.w))).r;\n"
    "                shf = ssum / 12.0;\n"
    "            }\n"
    "            if (uShadow2 > 0.5 && vShCoord2.w > 0.0) {\n"
    "                if (wb > 0.001) {\n"
    "                    vec4 shC2 = vec4(vShCoord2.xy + uShCorr2 * vShCoord2.w, vShCoord2.z, vShCoord2.w);\n"
    "                    float shf2 = 1.0;\n"
    "                    if (uShPcss > 0.5) {\n"
    "                        vec2 buv2 = shC2.xy / shC2.w;\n"
    "                        float rd2 = shC2.z / shC2.w;\n"
    "                        float distR2 = uShDepth.x + rd2 * uShDepth.y - uShLightDist;\n"
    "                        float lightDiam2 = (uShLight.y > 0.5) ? uShLight.x * distR2 * 2.0 : uShLight.x * 2.0;\n"
    "                        vec2 sUv2 = vec2(clamp(lightDiam2 * 0.5, 0.05, 4.0) / (2.0 * uShHalf.y));\n"
    "                        float bsum2 = 0.0; float bcnt2 = 0.0;\n"
    "                        for (int ti = 0; ti < 12; ti++) {\n"
    "                            float bd2 = texture2D(uDepthMap2, buv2 + pk[ti] * sUv2).r;\n"
    "                            if (bd2 < rd2 - 0.0008) { bsum2 += bd2; bcnt2 += 1.0; }\n"
    "                        }\n"
    "                        if (bcnt2 > 0.5) {\n"
    "                            float distB2 = uShDepth.x + (bsum2 / bcnt2) * uShDepth.y - uShLightDist;\n"
    "                            float penW2 = (uShLight.y > 0.5) ? uShLight.x * (distR2 - distB2) : lightDiam2 * (distR2 - distB2) / max(distB2, 0.25);\n"
    "                            vec2 pUv2 = vec2(max(clamp(penW2, 0.0, 3.0) / (2.0 * uShHalf.y), uShTexel.x * 0.75));\n"
    "                            float ssum2 = 0.0;\n"
    "                            for (int ti = 0; ti < 12; ti++)\n"
    "                                ssum2 += vec4(shadow2DProj(uShadowMap2, vec4(shC2.xy + pk[ti] * pUv2 * shC2.w, shC2.z, shC2.w))).r;\n"
    "                            shf2 = ssum2 / 12.0;\n"
    "                        }\n"
    "                    } else {\n"
    "                        float gap2 = 0.12;\n"
    "                        float probes2[5];\n"
    "                        probes2[0] = 0.004; probes2[1] = 0.012; probes2[2] = 0.025; probes2[3] = 0.05; probes2[4] = 0.09;\n"
    "                        for (int pi = 0; pi < 5; pi++) {\n"
    "                            float pr = vec4(shadow2DProj(uShadowMap2, vec4(shC2.xy, shC2.z - probes2[pi] * shC2.w, shC2.w))).r;\n"
    "                            if (pr > 0.5) { gap2 = probes2[pi]; break; }\n"
    "                        }\n"
    "                        float pen2 = clamp(gap2 * uShPen2, 1.0, 9.0);\n"
    "                        float ssum2 = 0.0;\n"
    "                        for (int ti = 0; ti < 12; ti++)\n"
    "                            ssum2 += vec4(shadow2DProj(uShadowMap2, vec4(shC2.xy + pk[ti] * uShTexel * pen2 * shC2.w, shC2.z, shC2.w))).r;\n"
    "                        shf2 = ssum2 / 12.0;\n"
    "                    }\n"
    "                    shf = mix(shf, shf2, wb);\n"
    "                }\n"
    "            }\n"
    "        }\n"
"        shf = mix(1.0, shf, smoothstep(uShGate.x, uShGate.y, abs(normalize(vWorldN).y)));\n"
    "        col += alb * diff0 * ndl * (0.45 + 0.55 * ao) * 1.25 * att0 * shf;\n"
    "        float shin = mix(120.0, 8.0, rough);\n"
    "        float spec = pow(max(dot(N, H), 0.0), shin) * step(0.0, ndl);\n"
    "        vec3 specCol = mix(vec3(1.0), alb, metal) * mix(0.30, 1.0, metal);\n"
    "        col += diff0 * spec * specCol * (1.0 - rough * 0.55) * (1.0 - uMatte * 0.75) * att0 * shf;\n"
    "        vec3 L1v = gl_LightSource[1].position.xyz - vEyePos;\n"
    "        float d1 = length(L1v);\n"
    "        float att1 = 1.0 / (gl_LightSource[1].constantAttenuation + gl_LightSource[1].linearAttenuation * d1 + gl_LightSource[1].quadraticAttenuation * d1 * d1);\n"
    "        vec3 L1 = L1v / max(d1, 0.001);\n"
    "        float ndl1 = max(dot(N, L1), 0.0);\n"
    "        col += alb * pow(gl_LightSource[1].diffuse.rgb, vec3(2.2)) * ndl1 * att1 * (0.45 + 0.55 * ao) * 1.25;\n"
    "        vec3 H1 = normalize(L1 + V);\n"
    "        float spec1 = pow(max(dot(N, H1), 0.0), shin) * step(0.0, ndl1);\n"
    "        col += pow(gl_LightSource[1].diffuse.rgb, vec3(2.2)) * spec1 * specCol * att1 * (1.0 - rough * 0.55) * (1.0 - uMatte * 0.75);\n"
    "        vec3 R = reflect(-V, N);\n"
    "        float fres = 0.04 + 0.96 * pow(1.0 - max(dot(N, V), 0.0), 5.0);\n"
    "        col += EnvReflect(wR, R, rough) * mix(fres, 1.0, metal) * mix(vec3(1.0), alb, metal)\n"
    "             * (1.0 - rough * rough) * ao * (1.0 - uMatte) * uEnvAmt * uEnvScale;\n"
    "        if (uFogOn > 0.5) {\n"
    "            float f = 1.0 - exp(-gl_Fog.density * gl_Fog.density * vFogDepth * vFogDepth);\n"
    "            col = mix(col, pow(gl_Fog.color.rgb, vec3(2.2)), clamp(f, 0.0, 1.0));\n"
    "        }\n"
    "        col = ACES(col * uExpo);\n"
    "        col = pow(col, vec3(1.0 / 2.2));\n"
    "        outCol = vec4(col, vColor.a);\n"
    "    }\n"
    "    gl_FragColor = outCol;\n"
    "}\n";

// the environment pair (v1.22): a 24-bit BMP equirect, the sharp
// one mipmapped so roughness can blur it in the shader
static GLuint RichLoadEnvTex(const char* path, bool mip) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    unsigned char hdr[54];
    if (fread(hdr, 1, 54, f) != 54) { fclose(f); return 0; }
    int dataOff = *(int*)(hdr + 10);
    int w = *(int*)(hdr + 18);
    int h = *(int*)(hdr + 22);
    short bpp = *(short*)(hdr + 28);
    if (bpp != 24 || w <= 0 || h == 0) { fclose(f); return 0; }
    bool flip = h > 0;
    if (h < 0) h = -h;
    int rowSize = ((w * 3 + 3) / 4) * 4;
    vector<unsigned char> data((size_t)rowSize * h);
    fseek(f, dataOff, SEEK_SET);
    if (fread(data.data(), 1, data.size(), f) != data.size()) { fclose(f); return 0; }
    fclose(f);
    vector<unsigned char> rgb((size_t)w * h * 3);
    for (int y = 0; y < h; y++) {
        int sy = flip ? (h - 1 - y) : y;
        for (int x = 0; x < w; x++) {
            const unsigned char* px = &data[(size_t)sy * rowSize + x * 3];
            unsigned char* dst = &rgb[((size_t)y * w + x) * 3];
            dst[0] = px[2]; dst[1] = px[1]; dst[2] = px[0];
        }
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (mip) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    }
    return tex;
}

static GLuint RichSolidTex(unsigned char r, unsigned char g, unsigned char b) {
    unsigned char px[3] = {r, g, b};
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    return t;
}

static GLuint RichCompile(GLenum type, const char* src) {
    GLuint sh = pCreateShader(type);
    pShaderSource(sh, 1, &src, 0);
    pCompileShader(sh);
    GLint ok = 0;
    pGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        pGetShaderInfoLog(sh, sizeof(log), 0, log);
        fprintf(stderr, "Rich shader compile failed: %s\n", log);
        return 0;
    }
    return sh;
}

static void* RichGetProc(const char* name) {
#ifdef _WIN32
    return (void*)wglGetProcAddress(name);
#else
    return (void*)glXGetProcAddress((const GLubyte*)name);
#endif
}

void InitRichRenderer() {
    if (richOK) return;
    pCreateShader = (PFNCREATESHADER)RichGetProc("glCreateShader");
    pShaderSource = (PFNSHADERSOURCE)RichGetProc("glShaderSource");
    pCompileShader = (PFNCOMPILESHADER)RichGetProc("glCompileShader");
    pGetShaderiv = (PFNGETSHADERIV)RichGetProc("glGetShaderiv");
    pGetShaderInfoLog = (PFNGETSHADERINFOLOG)RichGetProc("glGetShaderInfoLog");
    pCreateProgram = (PFNCREATEPROGRAM)RichGetProc("glCreateProgram");
    pAttachShader = (PFNATTACHSHADER)RichGetProc("glAttachShader");
    pLinkProgram = (PFNLINKPROGRAM)RichGetProc("glLinkProgram");
    pGetProgramiv = (PFNGETPROGRAMIV)RichGetProc("glGetProgramiv");
    pUseProgram = (PFNUSEPROGRAM)RichGetProc("glUseProgram");
    pGetUniformLocation = (PFNGETUNIFORMLOC)RichGetProc("glGetUniformLocation");
    pUniform1i = (PFNUNIFORM1I)RichGetProc("glUniform1i");
    pUniform1f = (PFNUNIFORM1F)RichGetProc("glUniform1f");
    pUniform2f = (PFNUNIFORM2F)RichGetProc("glUniform2f");
    pUniform3f = (PFNUNIFORM3F)RichGetProc("glUniform3f");
    pUniformMatrix3fv = (PFNUNIFORMMATRIX3FV)RichGetProc("glUniformMatrix3fv");
    pUniformMatrix4fv = (PFNUNIFORMMATRIX4FV)RichGetProc("glUniformMatrix4fv");
    pActiveTexture = (PFNACTIVETEX)RichGetProc("glActiveTexture");
    if (!pCreateShader || !pUseProgram || !pActiveTexture) return;
    GLuint vs = RichCompile(GL_VERTEX_SHADER, RICH_VS);
    GLuint fs = RichCompile(GL_FRAGMENT_SHADER, RICH_FS);
    if (!vs || !fs) return;
    richProg = pCreateProgram();
    pAttachShader(richProg, vs);
    pAttachShader(richProg, fs);
    pLinkProgram(richProg);
    GLint ok = 0;
    pGetProgramiv(richProg, GL_LINK_STATUS, &ok);
    if (!ok) { richProg = 0; return; }
    uLocTex = pGetUniformLocation(richProg, "uTex");
    uLocNor = pGetUniformLocation(richProg, "uNor");
    uLocArm = pGetUniformLocation(richProg, "uArm");
    uLocFlat = pGetUniformLocation(richProg, "uFlat");
    uLocFog = pGetUniformLocation(richProg, "uFogOn");
    uLocUp = pGetUniformLocation(richProg, "uUpEye");
    uLocLampDir = pGetUniformLocation(richProg, "uLampDirEye");
    uLocNorStr = pGetUniformLocation(richProg, "uNorStrength");
    uLocEnvMap = pGetUniformLocation(richProg, "uEnvMap");
    uLocEnvIrr = pGetUniformLocation(richProg, "uEnvIrr");
    uLocEnvOK = pGetUniformLocation(richProg, "uEnvOK");
    uLocLampW = pGetUniformLocation(richProg, "uLampDirW");
    uLocMatte = pGetUniformLocation(richProg, "uMatte");
    uLocHasNor = pGetUniformLocation(richProg, "uHasNor");
    uLocExpo = pGetUniformLocation(richProg, "uExpo");
    uLocAmb = pGetUniformLocation(richProg, "uAmb");
    uLocRough = pGetUniformLocation(richProg, "uRough");
    uLocEnvAmt = pGetUniformLocation(richProg, "uEnvAmt");
    uLocViewRot = pGetUniformLocation(richProg, "uViewInvRot");
    uLocViewT = pGetUniformLocation(richProg, "uViewT");
    uLocAtten = pGetUniformLocation(richProg, "uAtten");
    uLocEnvScale = pGetUniformLocation(richProg, "uEnvScale");
    uLocShadowMap = pGetUniformLocation(richProg, "uShadowMap");
    uLocShadow = pGetUniformLocation(richProg, "uShadow");
    uLocShTexel = pGetUniformLocation(richProg, "uShTexel");
    uLocShadowMat = pGetUniformLocation(richProg, "uShadowMat");
    uLocShBiasW = pGetUniformLocation(richProg, "uShBiasW");
    uLocShPen = pGetUniformLocation(richProg, "uShPen");
    uLocShadowMap2 = pGetUniformLocation(richProg, "uShadowMap2");
    uLocShadow2 = pGetUniformLocation(richProg, "uShadow2");
    uLocShadowMat2 = pGetUniformLocation(richProg, "uShadowMat2");
    uLocShBiasW2 = pGetUniformLocation(richProg, "uShBiasW2");
    uLocShPen2 = pGetUniformLocation(richProg, "uShPen2");
    uLocShBlend = pGetUniformLocation(richProg, "uShBlend");
    uLocShGate = pGetUniformLocation(richProg, "uShGate");
    uLocDepthMap = pGetUniformLocation(richProg, "uDepthMap");
    uLocDepthMap2 = pGetUniformLocation(richProg, "uDepthMap2");
    uLocShPcss = pGetUniformLocation(richProg, "uShPcss");
    uLocShDepth = pGetUniformLocation(richProg, "uShDepth");
    uLocShLight = pGetUniformLocation(richProg, "uShLight");
    uLocShHalf = pGetUniformLocation(richProg, "uShHalf");
    uLocShCorr = pGetUniformLocation(richProg, "uShCorr");
    uLocShCorr2 = pGetUniformLocation(richProg, "uShCorr2");
    uLocShLightDist = pGetUniformLocation(richProg, "uShLightDist");
    richWhiteTex = RichSolidTex(255, 255, 255);
    richFlatNorTex = RichSolidTex(128, 128, 255);
    richDefArmTex = RichSolidTex(255, 128, 0); // AO 1, roughness 0.5, no metal
    richEnvTex = RichLoadEnvTex("textures/env_map.bmp", true);
    richEnvIrrTex = RichLoadEnvTex("textures/env_irr.bmp", false);
    richOK = true;
}

bool RichActive() { return settings.rich && richOK; }
bool RichReady() { return richOK; } // v1.41: lets the UI say honestly when Rich was requested but failed to initialise

// binds the three default maps; textured draws rebind unit 0 (and
// the room models units 1/2) with their own maps as they go
void RichBegin(bool fogOn, float lampX, float lampY, float lampZ) {
    if (!RichActive()) return;
    pUseProgram(richProg);
    pUniform1i(uLocTex, 0);
    pUniform1i(uLocNor, 1);
    pUniform1i(uLocArm, 2);
    pUniform1i(uLocEnvMap, 3);
    pUniform1i(uLocEnvIrr, 4);
    pUniform1f(uLocEnvOK, (richEnvTex && richEnvIrrTex) ? 1.0f : 0.0f);
    {
        float ll = sqrtf(lampX * lampX + lampY * lampY + lampZ * lampZ);
        if (ll > 0.001f) pUniform3f(uLocLampW, lampX / ll, lampY / ll, lampZ / ll);
    }
    pUniform1f(uLocFlat, 0.0f);
    pUniform1f(uLocFog, fogOn ? 1.0f : 0.0f);
    pUniform1f(uLocNorStr, 1.0f);
    pUniform1f(uLocMatte, 1.0f); // v1.36: the world is matte by default; gloss is opt-in (the board and pieces ask for it)
    pUniform1f(uLocHasNor, 0.0f);
    pUniform1f(uLocExpo, 1.30f);
    pUniform1f(uLocAmb, 1.15f); // ambient gain on the scene's OWN light ambient (v1.36: the HDRI no longer lights the room)
    pUniform1f(uLocRough, -1.0f);
    pUniform1f(uLocEnvAmt, 0.0f); // no photo reflection unless a surface opts in
    {   // v1.36: falloff and reflection strength follow the scene's own
        // light - an intimate lamp pools, a moon stays faint, a sun carries
        static const float attenByScene[4] = {0.030f, 0.045f, 0.010f, 0.055f};
        int sc = settings.scene < 0 ? 0 : (settings.scene > 3 ? 3 : settings.scene);
        pUniform1f(uLocAtten, attenByScene[sc]);
        float dc[4] = {0.4f, 0.4f, 0.4f, 1.0f};
        glGetLightfv(GL_LIGHT0, GL_DIFFUSE, dc);
        float lum = 0.2126f * dc[0] + 0.7152f * dc[1] + 0.0722f * dc[2];
        pUniform1f(uLocEnvScale, 0.20f + 0.80f * lum);
    }
    if (pActiveTexture) { pActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, 0); pActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, 0); pActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, 0); pActiveTexture(GL_TEXTURE8); glBindTexture(GL_TEXTURE_2D, 0); pActiveTexture(GL_TEXTURE0); } // units 5/7 are the shadow maps', 6/8 their raw-depth twins (v1.37/v1.39/v1.44)
    pUniform1i(uLocShadowMap2, 7);
    pUniform1f(uLocShadow2, 0.0f);
    pUniform1i(uLocShadowMap, 5);
    pUniform1f(uLocShadow, 0.0f); // RenderShadowMap turns it on when a map exists
    pUniform1i(uLocDepthMap, 6);
    pUniform1i(uLocDepthMap2, 8);
    pUniform1f(uLocShPcss, 0.0f); // v1.44: PCSS off until RichShadowUpdate confirms the raw-depth twins exist
    pUniform2f(uLocShCorr, 0.0f, 0.0f);
    pUniform2f(uLocShCorr2, 0.0f, 0.0f);
    pUniform1f(uLocShLightDist, 0.0f);
    pUniform2f(uLocShBlend, 11.0f, 12.5f); // v1.43: defaults equal the pre-table literals, so scenes that render no map this frame (the Rich Study) sample exactly as before; RichShadowUpdate overwrites them per scene
    pUniform2f(uLocShGate, 0.30f, 0.55f);
    pUniform2f(uLocShTexel, 1.0f / 1024.0f, 1.0f / 1024.0f);
    float mv[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, mv);
    {   // the view transform at frame start is a pure orbit (no scale):
        // its inverse rotation takes eye-space normals/positions back to
        // world space exactly, whatever the model transforms do (v1.36)
        float inv[9] = {mv[0], mv[4], mv[8], mv[1], mv[5], mv[9], mv[2], mv[6], mv[10]};
        if (pUniformMatrix3fv) pUniformMatrix3fv(uLocViewRot, 1, GL_FALSE, inv);
        pUniform3f(uLocViewT, mv[12], mv[13], mv[14]);
    }
    // world up and the lamp direction, carried into eye space
    float ux = mv[1], uy = mv[5], uz = mv[9];
    float ul = sqrtf(ux * ux + uy * uy + uz * uz);
    if (ul > 0.001f) pUniform3f(uLocUp, ux / ul, uy / ul, uz / ul);
    float ex = mv[0] * lampX + mv[4] * lampY + mv[8] * lampZ + mv[12];
    float ey = mv[1] * lampX + mv[5] * lampY + mv[9] * lampZ + mv[13];
    float ez = mv[2] * lampX + mv[6] * lampY + mv[10] * lampZ + mv[14];
    float el = sqrtf(ex * ex + ey * ey + ez * ez);
    if (el > 0.001f) pUniform3f(uLocLampDir, ex / el, ey / el, ez / el);
    pActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, richEnvIrrTex);
    pActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, richEnvTex);
    pActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, richDefArmTex);
    pActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, richFlatNorTex);
    pActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, richWhiteTex);
}

void RichEnd() {
    if (!RichActive()) return;
    pUseProgram(0);
    pActiveTexture(GL_TEXTURE0);
}

// flat-colour mode for the unlit overlay draws inside the 3D pass
// (glow markers, shadow quads, contact shadows, the bulb): the
// shader outputs glColor untouched, exactly like the fixed path
void ShaderFlat() { if (RichActive()) pUniform1f(uLocFlat, 1.0f); }
void ShaderLit() { if (RichActive()) pUniform1f(uLocFlat, 0.0f); }

// per-surface terms for the lit path (v1.25): matte = a mapless
// flat-colour material (the furniture kit) - no normal perturbation,
// no environment reflection, neutral ambient, its own exposure;
// hasNor = a real normal map is bound on unit 1
void RichSetSurface(float matte, float hasNor, float expo) {
    if (!RichActive()) return;
    pUniform1f(uLocMatte, matte);
    pUniform1f(uLocHasNor, hasNor);
    pUniform1f(uLocExpo, expo);
}

// explicit material terms (v1.36): rough >= 0 overrides the ARM/default
// roughness; envAmt scales the environment reflection (0 = none)
void RichShadowUpdate(unsigned int tex, const float* mat, int size, float halfWorld, unsigned int tex2, const float* mat2, float halfWorld2, unsigned int rawTex, unsigned int rawTex2, float corrU, float corrV, float corrU2, float corrV2, float lightDist) {
    if (!richOK || !pUniform1f) return;
    if (pActiveTexture) { pActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, tex); pActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, tex2); pActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, rawTex); pActiveTexture(GL_TEXTURE8); glBindTexture(GL_TEXTURE_2D, rawTex2); pActiveTexture(GL_TEXTURE0); }
    if (pUniformMatrix4fv) { pUniformMatrix4fv(uLocShadowMat, 1, GL_FALSE, mat); pUniformMatrix4fv(uLocShadowMat2, 1, GL_FALSE, mat2); }
    pUniform2f(uLocShTexel, 1.0f / (float)size, 1.0f / (float)size);
    float texelWorld = 2.0f * halfWorld / (float)size;
    pUniform1f(uLocShBiasW, texelWorld * 1.6f); // normal-offset bias base, ~1.6 texels, slope-scaled in the vertex shader (v1.38/v1.39)
    const ShadowConfig& cfg = CurrentShadowCfg(); // v1.43: the table feeds the shader now (values unchanged in S1)
    pUniform1f(uLocShPen, cfg.penScale); // penumbra growth per unit of blocker gap (v1.38 heuristic; true PCSS reads lightRadius/lightAngle from S2)
    pUniform2f(uLocShBlend, cfg.blendStart, cfg.blendEnd);
    pUniform2f(uLocShGate, cfg.gateLo, cfg.gateHi);
    float texelWorld2 = 2.0f * halfWorld2 / (float)size;
    pUniform1f(uLocShBiasW2, texelWorld2 * 1.6f);
    pUniform1f(uLocShPen2, cfg.penScale * (halfWorld / halfWorld2)); // the same world softness is more texels on the tight map
    // v1.44 (S2): true PCSS inputs - the raw-depth twins switch the
    // shader from the probe heuristic to a real blocker search; the
    // ortho light projection makes texture depth linear in distance,
    // so (near, far-near) converts samples to world units exactly.
    // Finite lights give a radius (the lamp: the drawn bulb, 0.30);
    // distant lights give tan(angular radius) instead.
    pUniform1f(uLocShPcss, rawTex != 0 ? 1.0f : 0.0f);
    pUniform2f(uLocShDepth, cfg.wide.nearP, cfg.wide.farP - cfg.wide.nearP);
    if (cfg.lightRadius > 0.0f) pUniform2f(uLocShLight, cfg.lightRadius, 0.0f);
    else pUniform2f(uLocShLight, tanf(cfg.lightAngle), 1.0f);
    pUniform2f(uLocShHalf, halfWorld, halfWorld2);
    pUniform2f(uLocShCorr, corrU, corrV);
    pUniform2f(uLocShCorr2, corrU2, corrV2);
    pUniform1f(uLocShLightDist, lightDist); // v1.44.1: PCSS distances are measured from the actual light - the shadow camera sits at twice its position, so raw map depths are offset by exactly this amount (review finding)
    pUniform1f(uLocShadow, 1.0f);
    pUniform1f(uLocShadow2, 1.0f);
}

void RichSetMaterial(float rough, float envAmt) {
    if (!RichActive()) return;
    pUniform1f(uLocRough, rough);
    pUniform1f(uLocEnvAmt, envAmt);
}

// unit-0 white: for draws that are plain colour in the fixed path
void RichBindWhite() {
    if (RichActive()) glBindTexture(GL_TEXTURE_2D, richWhiteTex);
}

// quality-tier model sets (v1.12): Hi = full-detail set, Lo = its
// low-poly twins; the original models/ set stays as the Low tier.
GLuint pieceListsHi[7] = {0, 0, 0, 0, 0, 0, 0};
GLuint pieceListsLo[7] = {0, 0, 0, 0, 0, 0, 0};
float MODEL_SHADOW_R_HI[7] = {0, 0.227f, 0.249f, 0.206f, 0.269f, 0.264f, 0.273f}; // Polyy.AI bake, 25 Nov 2026
float MODEL_SHADOW_R_LO[7] = {0, 0.227f, 0.248f, 0.206f, 0.269f, 0.264f, 0.273f}; // Polyy.AI low-poly bake
GLuint pieceTexLight[7] = {0, 0, 0, 0, 0, 0, 0};
GLuint pieceTexDark[7] = {0, 0, 0, 0, 0, 0, 0};
GLuint boardTex = 0;

