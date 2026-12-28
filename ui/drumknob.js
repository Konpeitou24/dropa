"use strict";

// ドラムの画面のつまみ。立体の形に光線を当てて描く(GPU)。
// 透明の樹脂は、表の映り込み → 中で屈折 → 軸か向こう側の面、の順にたどる。黒いつまみは不透明
const kDrumKnobShader = `
vec3 VIEW;    // 視線。つまみごとに、見る人の目(面の真ん中より少し下)からの向きにする
const float TALL = 2.0;
float turn;   // このつまみの回し角
float lamp;   // 中のランプ(0 消灯 1 点灯)
const vec3 WARM = vec3(1.0, 0.52, 0.16);

// 明かりの置き方: 左上の大きな面光源、右の細い光、天井のうっすらした明るさ
vec3 studio(vec3 d) {
    vec3 c = mix(vec3(0.05, 0.045, 0.045), vec3(0.34, 0.33, 0.33), smoothstep(-0.2, 1.0, d.z));
    c += vec3(1.5, 1.46, 1.4) * smoothstep(0.80, 0.93, dot(d, normalize(vec3(-0.62, -0.25, 0.74))));
    c += vec3(1.1, 1.08, 1.05) * smoothstep(0.90, 0.975, dot(d, normalize(vec3(0.92, 0.12, 0.38))));
    c += vec3(0.7, 0.68, 0.66) * smoothstep(0.93, 0.99, dot(d, normalize(vec3(-0.85, 0.45, 0.28))));
    c += vec3(0.35, 0.16, 0.08) * pow(max(dot(d, normalize(vec3(0.2, 0.95, 0.2))), 0.0), 6.0);
    return c;
}

// 胴は下が縦の刻み、上は一回り細いつるっとした首。角は丸める
float shape(vec3 p) {
    float a = atan(p.y, p.x) - turn;
    float ribbed = 1.0 - smoothstep(1.38, 1.5, p.z);
    float radius = mix(0.90, 0.99 + 0.028 * clamp(cos(a * 30.0) * 2.0, -1.0, 1.0), ribbed);
    vec2 d = vec2(length(p.xy) - radius + 0.13, abs(p.z - TALL * 0.5) - TALL * 0.5 + 0.13);
    return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - 0.13;
}
vec3 slope(vec3 p) {
    const vec2 e = vec2(0.006, -0.006);
    return normalize(e.xyy * shape(p + e.xyy) + e.yyx * shape(p + e.yyx) + e.yxy * shape(p + e.yxy) + e.xxx * shape(p + e.xxx));
}
// 中の軸(平らな面が1つある丸棒)
float shaft(vec3 p) {
    vec2 at = mat2(cos(turn), -sin(turn), sin(turn), cos(turn)) * p.xy;
    return max(max(length(p.xy) - 0.40, p.z - 1.3), at.x - 0.28);
}

// つまみの下の面: 金の輪と、くぼみ
vec3 seat(vec3 under, vec2 at) {
    float d = length(at);
    vec3 c = mix(under, vec3(0.80, 0.71, 0.52), smoothstep(0.05, 0.0, abs(d - 1.34) - 0.07));
    c = mix(c, vec3(0.025, 0.022, 0.02), smoothstep(1.2, 1.14, d));
    return mix(c, vec3(0.16, 0.14, 0.12), smoothstep(0.06, 0.0, abs(d - 1.1) - 0.02));
}

// q は根元の中心からの位置(半径が 1)。rgb と、つまみに覆われる割合を返す
vec4 knobRay(vec2 q, vec3 under, bool dark) {
    vec3 ro = vec3(q, 0.0) - VIEW * 6.0;   // q は面の上の点(画面の点そのもの)
    float t = 2.6, h = 1.0;
    for (int i = 0; i < 64 && t < 9.5; i++) {
        h = shape(ro + VIEW * t);
        if (h < 0.002) break;
        t += h * 0.8;
    }
    if (h > 0.01) return vec4(0.0);
    vec3 p = ro + VIEW * t, n = slope(p);
    float facing = clamp(-dot(n, VIEW), 0.0, 1.0);
    float fresnel = 0.04 + 0.96 * pow(1.0 - facing, 5.0);
    vec3 mirror = studio(reflect(VIEW, n));
    float top = smoothstep(0.85, 0.99, n.z) * smoothstep(TALL - 0.2, TALL - 0.02, p.z);
    vec2 way = vec2(sin(turn), -cos(turn));
    float along = dot(p.xy, way);
    float mark = top * smoothstep(0.085, 0.05, length(p.xy - way * clamp(along, 0.28, 0.82)));

    if (dark) {
        vec3 c = vec3(0.045) * (0.4 + 0.9 * max(dot(n, normalize(vec3(-0.5, -0.3, 0.8))), 0.0));
        c += mirror * (fresnel * 0.8 + 0.07);
        return vec4(mix(c, vec3(0.93), mark), 1.0);
    }

    vec3 dir = refract(VIEW, n, 1.0 / 1.49);
    float s = 0.02;
    bool core = false;
    vec3 x = p + dir * s;
    for (int i = 0; i < 56; i++) {
        x = p + dir * s;
        float wall = -shape(x), axle = shaft(x);
        if (axle < 0.004) { core = true; break; }
        if (wall < 0.002 && s > 0.06) break;
        s += max(min(wall, axle) * 0.8, 0.012);
    }
    vec3 behind;
    if (core) {
        vec3 m = x.z > 1.28 ? vec3(0.0, 0.0, 1.0) : normalize(vec3(x.xy, 0.0));
        behind = vec3(0.10, 0.09, 0.09) + studio(reflect(dir, m)) * 0.34;
    } else {
        vec3 m = -slope(x), out_ = refract(dir, m, 1.49);
        if (dot(out_, out_) < 0.5) out_ = reflect(dir, m);       // 全反射
        behind = studio(out_) * 1.2 + 0.08;
        if (out_.z < -0.05) {
            vec2 hit = x.xy + out_.xy * (x.z / -out_.z);
            behind = mix(seat(under, hit) * 1.5, behind, 0.3);
        }
        behind += studio(reflect(dir, m)) * 0.55;                 // 裏の面の映り込み(刻みの縞になる)
    }
    vec3 c = behind * exp(-s * vec3(0.05, 0.06, 0.075));
    float lit = 0.62 + 0.38 * dot(n, normalize(vec3(-0.66, -0.2, 0.72)));
    c = mix(c, vec3(0.90, 0.88, 0.86) * lit, 0.34);              // 樹脂の白い濁り(中で光が散る)
    float groove = cos((atan(p.y, p.x) - turn) * 30.0);
    c *= 1.0 + 0.22 * groove * (1.0 - smoothstep(1.38, 1.5, p.z)) * (1.0 - top);   // 刻みの山は明るく、谷は暗く
    c += mirror * (fresnel + 0.07);
    float frost = top * (0.55 + 0.25 * fract(sin(dot(floor(p.xy * 90.0), vec2(12.99, 78.23))) * 43758.5));
    c = mix(c, vec3(0.74, 0.72, 0.70) + 0.2 * smoothstep(0.7, -0.9, p.x + p.y), frost * 0.8);
    c += 0.35 * smoothstep(0.09, 0.0, abs(length(p.xy) - 0.8)) * smoothstep(TALL - 0.25, TALL, p.z) * smoothstep(0.2, -0.8, p.x * 0.7 + p.y * 0.7);
    // 中の根元に置いた小さな電球: 樹脂の濁りで散って、側面の下ほど明るくにじむ。天面はほとんど変えない
    float low = 1.0 - smoothstep(0.35, TALL, p.z);
    float warm = lamp * (1.0 - 0.97 * top) * (0.25 + 0.75 * low);
    c = mix(c, WARM * (0.86 + 0.22 * groove + 0.18 * low), warm * 0.7);
    c += lamp * vec3(0.05, 0.022, 0.004) * (1.0 - smoothstep(0.0, 0.16, abs(length(p.xy) - 0.78))) * top;  // 天面のふちに少し透ける
    c = mix(c, vec3(0.16, 0.14, 0.13), mark);
    return vec4(c, 1.0);
}

// 影と座の上に、2×2 の点を取ってなめらかに重ねる
vec3 knobAt(vec3 c, vec2 q, float r, float value, bool dark, vec2 lean) {
    VIEW = normalize(vec3(lean, -1.0));
    turn = radians(-135.0 + 270.0 * value);
    vec2 at = q / r;
    vec3 under = c;
    c = seat(c, at);
    c += lamp * WARM * 0.16 * exp(-max(length(at) - 0.95, 0.0) * 3.2);  // 根元から座へこぼれる光
    c *= 1.0 - 0.55 * exp(-max(length((at - vec2(0.28, 0.22)) / vec2(1.05, 0.8)) - 0.95, 0.0) * 5.0);
    vec2 reach = lean * TALL;   // 天面が外へずれる分
    if (length(at - reach * clamp(dot(at, reach) / max(dot(reach, reach), 0.001), 0.0, 1.0)) > 1.15) return c;
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 4; i++) {
        vec2 jitter = (vec2(float(i & 1), float(i >> 1)) - 0.5) * 0.5 / r;
        vec4 k = knobRay(at + jitter, under, dark);
        sum += mix(c, k.rgb, k.a);
    }
    return sum * 0.25;
}
`;
