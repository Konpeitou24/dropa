"use strict";

// ドラムの画面の面を GPU(WebGL2)で描く。部品の場所は DOM から受け取り、厚み・影・金属の筋・
// ランプの光をシェーダーで作る。文字とアイコンと操作は、上に重ねた DOM が受け持つ。
// 描くのは変わった所だけ。シェーダーの準備は裏で進めて、画面を固まらせない
const kDrumParts = { screen: 1, button: 2, key: 3, tray: 4, jack: 5, round: 6, slot: 7, knob: 8, black: 9, power: 10, darkKey: 11 };
const kDrumMaxParts = 96;  // キーが16個並ぶと、下の段のつまみも16個

const drumFragment = `#version 300 es
precision highp float;
uniform vec2 size;
uniform float unit;               // 1vw の画素数
uniform vec3 tint;
uniform int count;
uniform vec4 box[${kDrumMaxParts}];   // 中心x, 中心y, 半幅, 半高
uniform vec4 look[${kDrumMaxParts}];  // 種類, 状態(0 通常 1 選択 2 使えない), 光, 押し込み
uniform vec4 clip;                // キーの溝(はみ出したキーは描かない)
out vec4 color;
const vec3 SUN = normalize(vec3(-0.4, -0.65, 0.65));

float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y); }
float rbox(vec2 p, vec2 b, float r) { vec2 q = abs(p) - b + r; return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r; }
float cover(float d) { return clamp(0.5 - d, 0.0, 1.0); }

// ふちを丸めた板の光り方。depth が正なら出っ張り、負ならくぼみ
vec3 bevel(vec2 p, vec2 b, float r, float width, float depth, vec3 base, float gloss) {
    vec2 e = vec2(1.0, 0.0);
    vec2 g = vec2(rbox(p + e.xy, b, r) - rbox(p - e.xy, b, r), rbox(p + e.yx, b, r) - rbox(p - e.yx, b, r)) * 0.5;
    float t = 1.0 - clamp(-rbox(p, b, r) / width, 0.0, 1.0);
    vec3 n = normalize(vec3(g * t * depth * 2.2, 1.0));
    float diffuse = dot(n, SUN);
    float spark = pow(max(dot(reflect(-SUN, n), vec3(0, 0, 1)), 0.0), 24.0);
    return base * (0.45 + 0.85 * diffuse) + gloss * spark;
}

const vec3 GOLD = vec3(0.83, 0.74, 0.55);
const vec3 RED = vec3(1.0, 0.34, 0.12);

` + kDrumKnobShader + `
// 大きさ・位置の違う円をいくつか重ねた模様。o は模様の中心からの位置(vw)。大きい円は面の外へはみ出す
float ringAt(vec2 o, vec2 at, float radius) { return smoothstep(0.14, 0.04, abs(length(o - at) - radius)); }
float circles(vec2 o) {
    float line = max(ringAt(o, vec2(-7.0, -2.0), 13.0), ringAt(o, vec2(8.0, -5.0), 15.0));
    line = max(line, max(ringAt(o, vec2(3.0, 11.0), 16.0), ringAt(o, vec2(13.0, 8.0), 7.0)));
    return max(line, max(ringAt(o, vec2(-11.0, 10.0), 5.0), ringAt(o, vec2(1.0, 1.0), 22.0)));
}
void main() {
    vec2 p = vec2(gl_FragCoord.x, size.y - gl_FragCoord.y);
    // 左は黒、右は金。境目はゆるい S 字
    float split = (67.0 - 6.0 * smoothstep(8.0, 34.0, p.y / unit)) * unit;
    vec3 black = vec3(0.078, 0.07, 0.066) + (noise(p * 0.9) - 0.5) * 0.028;
    float hair = noise(vec2(p.x * 0.015, p.y * 1.3)) - 0.5 + (noise(vec2(p.x * 0.06, p.y * 2.7)) - 0.5) * 0.5;
    float sweep = exp(-pow((p.x - p.y * 0.8 - size.x * 0.62) / (size.x * 0.16), 2.0));
    vec3 gold = GOLD + hair * 0.09 + sweep * 0.13 - p.y / size.y * 0.1;
    vec2 core = (p - vec2(80.0, 37.0) * unit) / unit;   // 共鳴器の下の幾何学模様(彫った溝と、その下の縁の光)
    if (p.y > 22.0 * unit) gold = mix(gold, vec3(1.0, 0.96, 0.80), 0.34 * circles(core) * smoothstep(23.0, 30.0, p.y / unit));   // 薄い金で、面の端に切れる
    vec3 c = mix(black, gold, smoothstep(split - 0.8, split + 0.8, p.x));
    c *= 1.0 - 0.5 * cover(abs(p.x - split) - 0.12 * unit);
    if (p.x < split) c *= 1.0 - 0.6 * exp(-(split - p.x) / (0.8 * unit));
    c += vec3(0.3, 0.26, 0.17) * exp(-abs(p.x - split - 0.18 * unit) / (0.12 * unit));
    // 鍵盤の段から下は、左右も含めて黒い本体。金の面はその手前で終わる
    float deck = clip.y - clip.w - 1.3 * unit;
    c = mix(c, black, cover(deck - p.y));
    c += vec3(0.16, 0.14, 0.11) * cover(abs(p.y - deck) - 0.1 * unit) * step(split, p.x);
    c += 0.18 * cover(abs(p.y - 1.0) - 1.0);
    for (int i = 0; i < 4; i++) {   // 四隅のねじ
        vec2 at = vec2((i & 1) == 0 ? 1.4 * unit : size.x - 1.4 * unit, i < 2 ? 1.4 * unit : size.y - 1.4 * unit);
        if (i == 1) continue;       // 右上は閉じるボタン
        vec2 q = p - at; float d = length(q) - 0.75 * unit;
        c *= 1.0 - 0.45 * exp(-max(length(q - vec2(0.1, 0.25) * unit) - 0.75 * unit, 0.0) / (0.3 * unit));
        float a = i == 0 || i == 3 ? 0.6 : -0.85;
        vec2 s = mat2(cos(a), -sin(a), sin(a), cos(a)) * q;
        vec3 head = bevel(q, vec2(0.75 * unit), 0.75 * unit, 0.45 * unit, 1.0, vec3(0.34), 0.6);
        head *= 1.0 - 0.75 * cover(rbox(s, vec2(0.52, 0.11) * unit, 0.05 * unit));
        c = mix(c, head, cover(d));
    }
    for (int i = 0; i < count; i++) {
        int kind = int(look[i].x);
        float state = look[i].y, glow = look[i].z, press = look[i].w;
        vec2 b = box[i].zw, q = p - box[i].xy;
        bool isKey = kind == 3 || kind == 11;
        float inside = isKey || kind == 7 ? cover(rbox(p - clip.xy, clip.zw, 0.9 * unit)) : 1.0;
        if (inside <= 0.0) continue;
        if (kind == 1) {          // 液晶
            c *= 1.0 - 0.6 * exp(-max(rbox(q - vec2(0.2, 0.8) * unit, b, 1.2 * unit), 0.0) / (0.8 * unit));
            vec3 rim = bevel(q, b, 1.2 * unit, 0.55 * unit, 1.0, vec3(0.085, 0.08, 0.08), 0.55);
            rim += 0.075 * smoothstep(0.1, -1.0, q.y / b.y) * smoothstep(1.0, -0.6, q.x / b.x);   // つやのある枠に映る照明
            rim += 0.22 * cover(abs(rbox(q, b, 1.2 * unit) + 0.16 * unit) - 0.04 * unit) * smoothstep(0.1, -1.0, q.y / b.y);
            c = mix(c, rim, cover(rbox(q, b, 1.2 * unit)));
            vec2 g = b - 1.0 * unit;
            float glass = rbox(q, g, 0.5 * unit);
            // ガラスへ向かって落ち込む斜面。下の面ほど光を拾う
            c = mix(c, mix(vec3(0.012), vec3(0.2, 0.17, 0.155), smoothstep(-0.2, 1.0, q.y / g.y)), cover(rbox(q, g + 0.34 * unit, 0.75 * unit)));
            vec3 lcd = vec3(0.038, 0.014, 0.01) + vec3(0.12, 0.028, 0.0) * exp(-dot(q / g, q / g) * 1.2);
            c = mix(c, lcd, cover(glass));
        } else if (kind == 4) {   // キーの面: シャンパン色の一枚板と、上の透明な帯
            float d = rbox(q, b, 0.7 * unit);
            // 掘り込み: 外へは影を落とさない。底へ下る斜めの壁を描く。光は左上からなので、上と左の壁は陰り、下と右の壁が光る
            vec2 side = q / b;
            float facing = abs(q.y) - b.y > abs(q.x) - b.x ? sign(side.y) : sign(side.x) * 0.6;
            vec3 slope_ = mix(vec3(0.01), vec3(0.19, 0.18, 0.17), smoothstep(-0.6, 1.0, facing));   // 黒い本体を掘った壁
            float rim_ = rbox(q, b + 0.55 * unit, 1.1 * unit);
            c = mix(c, slope_, cover(rim_));
            c += 0.14 * cover(abs(rim_ - 0.06 * unit) - 0.08 * unit) * smoothstep(0.0, 1.0, facing);   // 下の角に当たる光
            vec3 plate = vec3(0.86, 0.80, 0.64) + (noise(p * vec2(0.05, 1.1)) - 0.5) * 0.05;
            float lip = smoothstep(1.0, -1.0, q.y - (-b.y + 1.6 * unit));
            plate = mix(plate, vec3(0.90, 0.90, 0.87) - 0.1 * smoothstep(-b.y, -b.y + 1.6 * unit, q.y), lip);
            plate += 0.12 * cover(abs(q.y + b.y - 0.25 * unit) - 0.08 * unit);
            c = mix(c, plate, cover(d));
        } else if (kind == 2) {   // 乳白の枠と灰色の天面。灯る時は枠の中から橙がにじむ
            float r = 0.55 * unit;
            float lit = max(press, state), warm = max(lit, glow * 0.55);
            c *= 1.0 - 0.6 * exp(-max(rbox(q - vec2(0.0, 0.25) * unit, b + 0.25 * unit, r), 0.0) / (0.35 * unit));
            c = mix(c, vec3(0.025), cover(rbox(q, b + 0.3 * unit, r + 0.2 * unit)));   // はまっている溝
            c += RED * warm * 0.22 * exp(-max(rbox(q, b, r), 0.0) / (0.7 * unit));
            float d = rbox(q, b, r);
            vec3 cap = bevel(q, b, r, 0.45 * unit, 1.0, vec3(0.80, 0.79, 0.76) - press * 0.08, 0.12);
            cap = mix(cap, vec3(1.0, 0.63, 0.42), warm * 0.65 * smoothstep(-0.3, 1.0, q.y / b.y));
            vec2 face = b - 0.62 * unit;
            float f = rbox(q, face, 0.25 * unit);
            vec3 pad = vec3(0.56, 0.565, 0.57) - 0.035 * (q.y / face.y) + (noise(p * 1.8) - 0.5) * 0.03;
            cap *= 1.0 - 0.12 * exp(-max(f, 0.0) / (0.14 * unit)) * step(0.0, f);
            cap = mix(cap, mix(pad, vec3(0.93, 0.62, 0.48), lit * 0.6), cover(f));
            c = mix(c, cap, cover(d));
        } else if (isKey) {       // 一枚の面に並ぶ平らなキー。丸い穴の中に赤いランプ
            float r = 0.25 * unit;
            float d = rbox(q, b, r);
            vec3 cap = kind == 11 ? vec3(0.055, 0.05, 0.048) : vec3(0.565, 0.57, 0.555);
            cap += (noise(p * 1.7) - 0.5) * 0.025 + 0.035 * (q.y / b.y);
            cap *= 1.0 - 0.16 * press;
            cap += RED * glow * 0.45;
            cap += 0.10 * cover(abs(d + 0.14 * unit) - 0.05 * unit);
            c = mix(c, cap, cover(d) * inside);
            vec2 hole = q - vec2(0.0, -b.y + 1.4 * unit);
            float lit = max(glow, 0.25);   // 鳴った時だけ光る。消えている時もうっすら赤い
            c = mix(c, mix(vec3(0.3, 0.08, 0.05), vec3(1.0, 0.55, 0.35), lit), cover(length(hole) - 0.48 * unit) * inside);
            c += RED * lit * 0.55 * exp(-max(length(hole) - 0.4 * unit, 0.0) / (0.6 * unit)) * inside;
            vec2 dot_ = q - vec2(0.0, -b.y - 0.85 * unit);   // 上の帯の小さな点。選んでいるキーはここだけ点く
            c = mix(c, mix(vec3(0.74, 0.72, 0.82), vec3(1.0, 0.55, 0.35), max(glow, state)), cover(length(dot_) - (0.26 + 0.1 * min(state, 1.0)) * unit) * inside);
            c += RED * min(state, 1.0) * 0.4 * exp(-max(length(dot_) - 0.3 * unit, 0.0) / (0.4 * unit)) * inside;
        } else if (kind == 7) {   // 段を足す場所と空き(まだ何も印刷していないキー)
            c = mix(c, vec3(0.67, 0.66, 0.62), 0.55 * cover(rbox(q, b, 0.25 * unit)) * inside);
        } else if (kind == 5) {   // MIDI IN: パネルに埋まった DIN 5ピン(180°)の受け口。出っ張らない
            float R = b.x, d = length(q);
            c = mix(c, vec3(0.01), cover(d - R));                                     // パネルの穴
            c += 0.22 * cover(abs(d - R - 0.07 * unit) - 0.06 * unit) * smoothstep(0.0, 1.0, q.y / R);  // 穴の下の縁に当たる光
            float brush = noise(vec2(atan(q.y, q.x) * 3.0, d * 1.6)) - 0.5;
            vec3 rim = vec3(0.56, 0.57, 0.58) - 0.22 * q.y / R * -1.0 + brush * 0.14;  // 面と同じ高さの薄い金属の輪
            c = mix(c, rim, cover(abs(d - R * 0.9) - R * 0.045));
            vec3 face = vec3(0.066, 0.068, 0.073) + (noise(p * 1.6) - 0.5) * 0.02;
            face *= 0.45 + 0.55 * smoothstep(-1.0, 0.1, q.y / R);                       // 奥まっているので上は影
            c = mix(c, face, cover(d - R * 0.76));
            c += 0.09 * cover(abs(d - R * 0.66) - R * 0.018) * (0.4 + 0.6 * smoothstep(-0.6, 0.8, q.y / R));  // 内側の段
            float key = rbox(q - vec2(0.0, 0.66 * R), vec2(0.15, 0.2) * R, 0.03 * R);   // 下の位置決めの溝
            c = mix(c, vec3(0.012), cover(key));
            c += 0.13 * cover(abs(key) - 0.02 * R) * step(0.56 * R, q.y) * cover(d - R * 0.76);
            for (int n = 0; n < 5; n++) {                                              // 規格の寸法: 直径 7mm の円に 45° おき、ピンは 1.45mm
                float a = radians(180.0 + 45.0 * float(n));
                vec2 h = q - vec2(cos(a), sin(a)) * R * 0.46;                          // R は約 7.6mm
                c += 0.2 * cover(abs(length(h) - R * 0.11) - R * 0.014) * smoothstep(-1.0, 1.0, h.y / (R * 0.1));
                c = mix(c, vec3(0.0), cover(length(h) - R * 0.095));
            }
            float ring = cover(abs(d - R * 0.9) - R * 0.045), disc = cover(d - R * 0.74) * (1.0 - cover(d - R * 0.6));
            for (int n = 0; n < 9; n++) {   // プラグがこすれる傷。金属の輪と端子の面の上だけに、円に沿って付く
                float k = float(n), from = k * 2.4 + 0.7, span = 0.18 + 0.4 * fract(k * 0.61);
                float turn = mod(atan(q.y, q.x) - from, 6.2832);
                float here = smoothstep(0.0, 0.08, turn) * smoothstep(span, span - 0.12, turn);
                bool metal = n < 6;
                float at = R * (metal ? 0.875 + 0.05 * fract(k * 0.37) : 0.63 + 0.09 * fract(k * 0.53)) + (turn - span * 0.5) * R * 0.04;
                float line = smoothstep(0.05 * unit, 0.01 * unit, abs(d - at)) * here;
                c = metal ? mix(c, vec3(fract(k * 0.5) < 0.25 ? 0.95 : 0.2), line * 0.75 * ring) : c + 0.09 * line * disc;
            }
            c += RED * (state > 0.5 ? 0.55 : 0.0) * exp(-abs(d - R * 0.76) / (0.14 * unit));
        } else if (kind == 6 || kind == 10) {   // 閉じる / 電源(音が出る時は赤いふち)
            c *= 1.0 - 0.45 * exp(-max(length(q - vec2(0.1, 0.4) * unit) - b.x, 0.0) / (0.4 * unit));
            c = mix(c, bevel(q, b, b.x, 0.6 * unit, 1.0, vec3(0.14, 0.14, 0.15), 0.5), cover(length(q) - b.x));
            if (kind == 10) c += RED * state * 0.9 * exp(-abs(length(q) - b.x * 1.12) / (0.14 * unit));
        } else if (kind == 8 || kind == 9) {
            c *= 1.0 - 0.2 * smoothstep(b.x * 1.15, b.x * 0.5, length(q - vec2(0.18, 0.26) * b.x));   // 右下へ落ちる影
            if (abs(q.x) < b.x * 1.8 && abs(q.y) < b.y * 1.8) {
                lamp = kind == 9 ? 0.0 : glow;
                c = knobAt(c, q - vec2(0.0, b.y * 0.06), b.x * 0.72, state, kind == 9, (box[i].xy - size * vec2(0.5, 0.6)) / (size.x * 3.0));
            }
        }
    }
    for (int i = 0; i < count; i++) {   // 掘り込みの壁の影は、底に並ぶキーやつまみの上にも落ちる
        if (int(look[i].x) != 4) continue;
        vec2 b = box[i].zw, q = p - box[i].xy;
        float floor_ = cover(rbox(q, b, 0.7 * unit));
        float wall = 0.6 * exp(-(q.y + b.y) / (1.1 * unit)) + 0.35 * exp(-(q.x + b.x) / (0.7 * unit));
        c *= 1.0 - min(wall, 0.7) * floor_;
    }
    // 面全体を1つの光(左上の窓)でそろえ、斜めの照り返しと、液晶の漏れ光を足す
    vec2 uv = p / size;
    c *= clamp(1.19 - 0.29 * length((uv - vec2(0.18, -0.12)) * vec2(0.8, 1.0)), 0.86, 1.15);
    c += vec3(0.055, 0.05, 0.045) * exp(-pow((uv.x * 0.62 + uv.y - 0.52) / 0.13, 2.0));
    c += vec3(0.03) * exp(-pow((uv.x * 0.62 + uv.y - 0.86) / 0.05, 2.0));
    for (int i = 0; i < count; i++) {
        if (int(look[i].x) != 1) continue;
        float out_ = rbox(p - box[i].xy, box[i].zw, 1.2 * unit);
        if (out_ > 0.0) c += vec3(0.07, 0.024, 0.004) * exp(-out_ / (1.3 * unit));
    }
    color = vec4(c + (hash(p) - 0.5) / 255.0, 1.0);
}`;

// host の中の部品を描く。parts() は { kind, node, state, glow, press } の並びを返す。GPU が使えなければ null(CSS の見た目のまま)
function createDrumFace(host, parts, tray) {
  const canvas = document.createElement("canvas");
  canvas.className = "drum-face";
  const gl = canvas.getContext("webgl2", { antialias: false, preserveDrawingBuffer: true });
  if (!gl) return null;
  const compile = (type, source) => {
    const shader = gl.createShader(type);
    gl.shaderSource(shader, source);
    gl.compileShader(shader);
    return shader;
  };
  const parallel = gl.getExtension("KHR_parallel_shader_compile");
  let program, uniform, waiting = [], last = null;
  // 準備ができるまで待つ間は CSS の見た目のまま。結果を急いで聞くと、そこで止まってしまう
  const ready = () => {
    if (parallel && !gl.getProgramParameter(program, parallel.COMPLETION_STATUS_KHR)) return void setTimeout(ready, 16);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) return console.error(gl.getProgramInfoLog(program));
    gl.useProgram(program);
    uniform = Object.fromEntries(["size", "unit", "tint", "count", "box", "look", "clip"].map((name) => [name, gl.getUniformLocation(program, name)]));
    last = null;
    host.classList.add("gl");
    paint();
    waiting.splice(0).forEach((then) => then());
  };
  const setup = () => {
    uniform = null;
    program = gl.createProgram();
    gl.attachShader(program, compile(gl.VERTEX_SHADER, `#version 300 es
void main() { gl_Position = vec4((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1, 0, 1); }`));
    gl.attachShader(program, compile(gl.FRAGMENT_SHADER, drumFragment));
    gl.linkProgram(program);
    ready();
  };
  host.prepend(canvas);
  canvas.addEventListener("webglcontextlost", (event) => { event.preventDefault(); host.classList.remove("gl"); });
  canvas.addEventListener("webglcontextrestored", () => setup());

  let frame = 0;
  function paint() {
    frame = 0;
    if (!uniform) return;
    const outer = host.getBoundingClientRect();
    if (!outer.width) return;
    const scale = devicePixelRatio || 1;
    const width = Math.round(outer.width * scale), height = Math.round(outer.height * scale);
    if (canvas.width !== width || canvas.height !== height) {
      Object.assign(canvas, { width, height });
      last = null;
    }
    gl.viewport(0, 0, width, height);
    const place = (node) => {
      const r = node.getBoundingClientRect();
      return [(r.x - outer.x + r.width / 2) * scale, (r.y - outer.y + r.height / 2) * scale, (r.width / 2) * scale, (r.height / 2) * scale];
    };
    const room = place(tray);
    const list = parts().filter(({ node }) => {
      const r = node.getBoundingClientRect(), t = tray.getBoundingClientRect();
      return !tray.contains(node) || (r.right > t.left && r.left < t.right);
    }).slice(0, kDrumMaxParts);
    const box = new Float32Array(kDrumMaxParts * 4), look = new Float32Array(kDrumMaxParts * 4);
    list.forEach(({ kind, node, state = 0, glow = 0, press = 0 }, i) => {
      box.set(place(node), i * 4);
      look.set([kDrumParts[kind], state, glow, press], i * 4);
    });
    const tint = ["ff", "5a", "20"];
    gl.uniform2f(uniform.size, width, height);
    gl.uniform1f(uniform.unit, width / 100);
    gl.uniform3f(uniform.tint, ...tint.map((hex) => parseInt(hex, 16) / 255));
    gl.uniform1i(uniform.count, list.length);
    gl.uniform4fv(uniform.box, box);
    gl.uniform4fv(uniform.look, look);
    gl.uniform4f(uniform.clip, ...room);
    for (const [x, y, w, h] of changed(box, look, list.length, width, height)) {
      gl.enable(gl.SCISSOR_TEST);
      gl.scissor(x, height - y - h, w, h);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
    }
    last = { box, look, count: list.length };
  }
  // 前に描いた時から変わった部品のまわり(影と光がこぼれる分も)だけを返す
  function changed(box, look, count, width, height) {
    if (!last) return [[0, 0, width, height]];
    const areas = [];
    for (let i = 0; i < Math.max(count, last.count); i++) {
      const same = [0, 1, 2, 3].every((n) => box[i * 4 + n] === last.box[i * 4 + n] && look[i * 4 + n] === last.look[i * 4 + n]);
      if (same) continue;
      for (const from of [box, last.box]) {
        const [x, y, w, h] = from.subarray(i * 4, i * 4 + 4);
        if (!w) continue;
        const spill = Math.max(w, h) * 0.6 + 0.03 * width;
        areas.push([x - w - spill, y - h - spill, x + w + spill, y + h + spill]);
      }
    }
    // 多い時(横に送った時など)は、まとめて1つにする
    const whole = areas.length > 8 ? [areas.reduce((a, b) => [Math.min(a[0], b[0]), Math.min(a[1], b[1]), Math.max(a[2], b[2]), Math.max(a[3], b[3])])] : areas;
    return whole.map(([left, top, right, bottom]) => {
      const x = Math.max(0, Math.floor(left)), y = Math.max(0, Math.floor(top));
      return [x, y, Math.max(0, Math.ceil(right) - x), Math.max(0, Math.ceil(bottom) - y)];
    });
  }
  const draw = () => { frame ||= requestAnimationFrame(paint); };
  new ResizeObserver(draw).observe(host);
  // 今すぐ描いて、GPU が描き終えるまで待つ(窓を見せる前に使う。初回はシェーダーの準備で時間がかかる)
  const finish = (then) => {
    const flush = () => { paint(); gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(4)); then?.(); };
    if (uniform) flush();
    else waiting.push(flush);
  };
  setup();
  return { draw, paint, finish };
}
