"use strict";

// ドラムの画面の面を GPU(WebGL2)で描く。部品の場所は DOM から受け取り、厚み・影・金属の筋・
// ランプの光をシェーダーで作る。文字とアイコンと操作は、上に重ねた DOM が受け持つ。
// 描くのは変わった時と、ランプが消えていく間だけ
const kDrumParts = { screen: 1, button: 2, key: 3, tray: 4, jack: 5, round: 6, slot: 7, knob: 8, black: 9, power: 10, darkKey: 11 };
const kDrumMaxParts = 48;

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
void main() {
    vec2 p = vec2(gl_FragCoord.x, size.y - gl_FragCoord.y);
    // 左は黒、右は金。境目はゆるい S 字
    float split = (53.0 - 7.0 * smoothstep(8.0, 34.0, p.y / unit)) * unit;
    vec3 black = vec3(0.078, 0.07, 0.066) + (noise(p * 0.9) - 0.5) * 0.028;
    float hair = noise(vec2(p.x * 0.015, p.y * 1.3)) - 0.5 + (noise(vec2(p.x * 0.06, p.y * 2.7)) - 0.5) * 0.5;
    float sweep = exp(-pow((p.x - p.y * 0.8 - size.x * 0.62) / (size.x * 0.16), 2.0));
    vec3 gold = GOLD + hair * 0.09 + sweep * 0.13 - p.y / size.y * 0.1;
    float ring = length(p - vec2(68.0 * unit, 20.0 * unit));
    gold += 0.09 * smoothstep(0.8, 0.0, abs(mod(ring, 4.2 * unit) - 2.1 * unit) - 0.4) * smoothstep(24.0 * unit, 6.0 * unit, ring);
    vec3 c = mix(black, gold, smoothstep(split - 0.8, split + 0.8, p.x));
    c *= 1.0 - 0.5 * cover(abs(p.x - split) - 0.12 * unit);
    if (p.x < split) c *= 1.0 - 0.6 * exp(-(split - p.x) / (0.8 * unit));
    c += vec3(0.3, 0.26, 0.17) * exp(-abs(p.x - split - 0.18 * unit) / (0.12 * unit));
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
            c = mix(c, bevel(q, b, 1.2 * unit, 0.5 * unit, 1.0, vec3(0.12, 0.11, 0.11), 0.3), cover(rbox(q, b, 1.2 * unit)));
            vec2 g = b - 1.0 * unit;
            float glass = rbox(q, g, 0.5 * unit);
            vec3 lcd = vec3(0.07, 0.022, 0.012) + vec3(0.16, 0.035, 0.0) * exp(-dot(q / g, q / g) * 1.4);
            lcd *= 0.6 + 0.4 * clamp(-glass / (1.4 * unit), 0.0, 1.0);
            lcd += 0.045 * smoothstep(0.02, 0.0, q.x / b.x * 0.55 + q.y / b.y + 0.35);
            c = mix(c, lcd, cover(glass));
        } else if (kind == 4) {   // キーの面: シャンパン色の一枚板と、上の透明な帯
            float d = rbox(q, b, 0.7 * unit);
            c *= 1.0 - 0.55 * exp(-max(rbox(q - vec2(0.5, 1.2) * unit, b, 0.7 * unit), 0.0) / (0.8 * unit));
            c = mix(c, vec3(0.03), cover(d - 0.3 * unit));
            vec3 plate = vec3(0.86, 0.80, 0.64) + (noise(p * vec2(0.05, 1.1)) - 0.5) * 0.05;
            float lip = smoothstep(1.0, -1.0, q.y - (-b.y + 1.6 * unit));
            plate = mix(plate, vec3(0.90, 0.90, 0.87) - 0.1 * smoothstep(-b.y, -b.y + 1.6 * unit, q.y), lip);
            plate += 0.12 * cover(abs(q.y + b.y - 0.25 * unit) - 0.08 * unit);
            c = mix(c, plate, cover(d));
        } else if (kind == 2) {   // 白い枠の四角いボタン。下から橙に光る
            float r = 0.7 * unit;
            vec2 down = vec2(0.0, press * 0.4 * unit);
            float side = rbox(q - vec2(0.0, 0.6 * unit), b, r);
            float lit = max(press, state);
            float under = max(lit, glow * 0.7);   // ふだんから下が橙に灯るボタン
            c += RED * under * 0.55 * exp(-max(rbox(q - vec2(0.0, 0.7 * unit), b, r), 0.0) / (0.9 * unit));
            c *= 1.0 - 0.5 * exp(-max(rbox(q - vec2(0.3, 1.1) * unit, b, r), 0.0) / (0.6 * unit));
            c = mix(c, mix(vec3(0.55, 0.52, 0.48), RED * 1.2, under), cover(side));
            q -= down;
            vec3 cap = bevel(q, b, r, 0.35 * unit, 1.0, vec3(0.95, 0.94, 0.91), 0.25);
            vec2 face = b - 0.6 * unit;
            vec3 pad = bevel(q, face, 0.4 * unit, 0.5 * unit, 0.5, vec3(0.53, 0.54, 0.55), 0.1);
            cap = mix(cap, mix(pad, vec3(1.0, 0.62, 0.45), lit * 0.8), cover(rbox(q, face, 0.4 * unit)));
            cap = mix(cap, vec3(1.0, 0.66, 0.42), under * 0.5 * smoothstep(-0.2, 1.0, q.y / b.y));
            c = mix(c, cap, cover(rbox(q, b, r)));
        } else if (isKey) {       // 一枚の面に並ぶ平らなキー。丸い穴の中に赤いランプ
            float r = 0.25 * unit;
            float d = rbox(q, b, r);
            vec3 cap = kind == 11 ? vec3(0.055, 0.05, 0.048) : vec3(0.565, 0.57, 0.555);
            cap += (noise(p * 1.7) - 0.5) * 0.025 + 0.035 * (q.y / b.y);
            cap *= 1.0 - 0.16 * press;
            cap += RED * (glow * 0.45 + state * 0.22 * smoothstep(-0.2, 1.0, q.y / b.y));
            cap += 0.10 * cover(abs(d + 0.14 * unit) - 0.05 * unit);
            c = mix(c, cap, cover(d) * inside);
            vec2 hole = q - vec2(-b.x * 0.34, -b.y + 1.35 * unit);
            float lit = max(glow, state);
            c = mix(c, vec3(0.88, 0.80, 0.60), cover(length(hole) - 0.52 * unit) * inside);
            c = mix(c, mix(vec3(0.05, 0.035, 0.03), vec3(1.0, 0.5, 0.25), lit), cover(length(hole) - 0.36 * unit) * inside);
            c += RED * lit * 0.7 * exp(-max(length(hole) - 0.3 * unit, 0.0) / (0.55 * unit)) * inside;
            vec2 dot_ = q - vec2(0.0, -b.y - 0.85 * unit);   // 上の帯の小さな点
            c = mix(c, mix(vec3(0.74, 0.72, 0.82), vec3(1.0, 0.6, 0.35), lit), cover(length(dot_) - 0.26 * unit) * inside);
        } else if (kind == 7) {   // 段を足す場所と空き(まだ何も印刷していないキー)
            c = mix(c, vec3(0.67, 0.66, 0.62), 0.55 * cover(rbox(q, b, 0.25 * unit)) * inside);
        } else if (kind == 5) {   // MIDI IN の端子(5ピン DIN)
            float radius = b.x, d = length(q);
            c *= 1.0 - 0.5 * exp(-max(length(q - vec2(0.2, 0.6) * unit) - radius, 0.0) / (0.5 * unit));
            c = mix(c, bevel(q, vec2(radius), radius, 0.7 * unit, 1.0, vec3(0.78, 0.79, 0.8), 0.8), cover(d - radius));
            c = mix(c, vec3(0.03), cover(d - radius * 0.76));
            c = mix(c, bevel(q, vec2(radius * 0.64), radius * 0.64, 0.4 * unit, -0.6, vec3(0.15, 0.155, 0.17), 0.1), cover(d - radius * 0.64));
            for (int n = 0; n < 5; n++) {
                float a = radians(180.0 - 45.0 * float(n));
                c = mix(c, vec3(0.0), cover(length(q - vec2(cos(a), sin(a)) * radius * 0.4) - radius * 0.085));
            }
            c += RED * (state > 0.5 ? 0.9 : 0.0) * exp(-abs(d - radius * 0.7) / (0.18 * unit));
        } else if (kind == 6 || kind == 10) {   // 閉じる / 電源(音が出る時は赤いふち)
            c *= 1.0 - 0.45 * exp(-max(length(q - vec2(0.1, 0.4) * unit) - b.x, 0.0) / (0.4 * unit));
            c = mix(c, bevel(q, b, b.x, 0.6 * unit, 1.0, vec3(0.14, 0.14, 0.15), 0.5), cover(length(q) - b.x));
            if (kind == 10) c += RED * state * 0.9 * exp(-abs(length(q) - b.x * 1.12) / (0.14 * unit));
        } else if (kind == 8 || kind == 9) {
            c *= 1.0 - 0.42 * smoothstep(b.x * 1.5, b.x * 0.3, length(q - vec2(0.55, 0.75) * b.x));   // 右下へ落ちる影
            if (abs(q.x) < b.x * 1.8 && abs(q.y) < b.y * 1.8) c = knobAt(c, q - vec2(0.0, b.y * 0.06), b.x * 0.72, state, kind == 9, (box[i].xy - size * vec2(0.5, 0.72)) / (size.x * 1.05));
        }
    }
    // 面全体を1つの光(左上の窓)でそろえ、斜めの照り返しと、液晶の漏れ光を足す
    vec2 uv = p / size;
    c *= clamp(1.19 - 0.29 * length((uv - vec2(0.18, -0.12)) * vec2(0.8, 1.0)), 0.86, 1.15);
    c += vec3(0.055, 0.05, 0.045) * exp(-pow((uv.x * 0.62 + uv.y - 0.52) / 0.13, 2.0));
    c += vec3(0.03) * exp(-pow((uv.x * 0.62 + uv.y - 0.86) / 0.05, 2.0));
    for (int i = 0; i < count; i++) {
        if (int(look[i].x) != 1) continue;
        float out_ = rbox(p - box[i].xy, box[i].zw, 1.2 * unit);
        if (out_ > 0.0) c += vec3(0.20, 0.07, 0.01) * exp(-out_ / (2.2 * unit));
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
    if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) console.error(gl.getShaderInfoLog(shader));
    return shader;
  };
  let program, uniform;
  const setup = () => {
    program = gl.createProgram();
    gl.attachShader(program, compile(gl.VERTEX_SHADER, `#version 300 es
void main() { gl_Position = vec4((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1, 0, 1); }`));
    gl.attachShader(program, compile(gl.FRAGMENT_SHADER, drumFragment));
    gl.linkProgram(program);
    gl.useProgram(program);
    uniform = Object.fromEntries(["size", "unit", "tint", "count", "box", "look", "clip"].map((name) => [name, gl.getUniformLocation(program, name)]));
  };
  setup();
  host.prepend(canvas);
  host.classList.add("gl");
  canvas.addEventListener("webglcontextlost", (event) => { event.preventDefault(); host.classList.remove("gl"); });
  canvas.addEventListener("webglcontextrestored", () => { setup(); host.classList.add("gl"); draw(); });

  let frame = 0;
  function paint() {
    frame = 0;
    const outer = host.getBoundingClientRect();
    if (!outer.width) return;
    const scale = devicePixelRatio || 1;
    const width = Math.round(outer.width * scale), height = Math.round(outer.height * scale);
    if (canvas.width !== width || canvas.height !== height) Object.assign(canvas, { width, height });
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
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  const draw = () => { frame ||= requestAnimationFrame(paint); };
  new ResizeObserver(draw).observe(host);
  return { draw, paint };
}
