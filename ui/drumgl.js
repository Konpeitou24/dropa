"use strict";

// ドラムの画面の面を GPU(WebGL2)で描く。部品の場所は DOM から受け取り、厚み・影・金属の筋・
// ランプの光をシェーダーで作る。文字とアイコンと操作は、上に重ねた DOM が受け持つ。
// 描くのは変わった時と、ランプが消えていく間だけ
const kDrumParts = { screen: 1, button: 2, key: 3, tray: 4, jack: 5, knob: 6, slot: 7 };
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

void main() {
    vec2 p = vec2(gl_FragCoord.x, size.y - gl_FragCoord.y);
    float split = 42.7 * unit;
    // 面: 左は梨地の黒い樹脂、右は髪の毛ほどの筋を引いた金属
    vec3 resin = vec3(0.085, 0.09, 0.10) + (noise(p * 0.9) - 0.5) * 0.025;
    float hair = noise(vec2(p.x * 0.015, p.y * 1.3)) - 0.5 + (noise(vec2(p.x * 0.06, p.y * 2.7)) - 0.5) * 0.5;
    float sweep = exp(-pow((p.x - p.y * 0.8 - size.x * 0.62) / (size.x * 0.16), 2.0));
    vec3 metal = vec3(0.74, 0.72, 0.68) + hair * 0.11 + sweep * 0.14 - p.y / size.y * 0.09;
    // しずくの波紋の刻印
    float ring = length(p - vec2(size.x - 8.0 * unit, 5.0 * unit));
    metal -= 0.07 * smoothstep(0.8, 0.0, abs(mod(ring, 3.4 * unit) - 1.7 * unit) - 0.3) * smoothstep(26.0 * unit, 8.0 * unit, ring);
    vec3 c = mix(resin, metal, smoothstep(split - 1.0, split + 1.0, p.x));
    c *= 1.0 - 0.7 * cover(abs(p.x - split) - 0.15 * unit);
    c += 0.25 * cover(abs(p.y - 1.0) - 1.0);
    // 四隅のねじ
    for (int i = 0; i < 4; i++) {
        vec2 at = vec2((i & 1) == 0 ? 1.5 * unit : size.x - 1.5 * unit, i < 2 ? 1.5 * unit : size.y - 1.5 * unit);
        vec2 q = p - at; float d = length(q) - 0.75 * unit;
        c *= 1.0 - 0.45 * exp(-max(length(q - vec2(0.1, 0.25) * unit) - 0.75 * unit, 0.0) / (0.3 * unit));
        float a = i == 0 || i == 3 ? 0.6 : -0.85;
        vec2 s = mat2(cos(a), -sin(a), sin(a), cos(a)) * q;
        vec3 head = bevel(q, vec2(0.75 * unit), 0.75 * unit, 0.45 * unit, 1.0, vec3(0.62), 0.6);
        head *= 1.0 - 0.75 * cover(rbox(s, vec2(0.52, 0.11) * unit, 0.05 * unit));
        c = mix(c, head, cover(d));
    }
    for (int i = 0; i < count; i++) {
        int kind = int(look[i].x);
        float state = look[i].y, glow = look[i].z, press = look[i].w;
        vec2 b = box[i].zw, q = p - box[i].xy;
        float inside = kind == 3 || kind == 7 ? cover(rbox(p - clip.xy, clip.zw, 0.9 * unit)) : 1.0;
        if (inside <= 0.0) continue;
        if (kind == 1) {          // 液晶: 樹脂の枠と、奥まったガラス
            c *= 1.0 - 0.5 * exp(-max(rbox(q - vec2(0.2, 0.7) * unit, b, 1.2 * unit), 0.0) / (0.7 * unit));
            c = mix(c, bevel(q, b, 1.2 * unit, 0.5 * unit, 1.0, vec3(0.23, 0.24, 0.27), 0.35), cover(rbox(q, b, 1.2 * unit)));
            vec2 g = b - 0.9 * unit;
            float glass = rbox(q, g, 0.5 * unit);
            vec3 lcd = vec3(0.025, 0.03, 0.035) + tint * 0.2 * exp(-dot(q / g, q / g) * 1.6);
            lcd *= 0.82 + 0.18 * step(1.0, mod(p.y, 3.0));
            lcd *= 0.55 + 0.45 * clamp(-glass / (1.4 * unit), 0.0, 1.0);
            lcd += 0.05 * smoothstep(0.02, 0.0, q.x / b.x * 0.55 + q.y / b.y + 0.35);
            c = mix(c, lcd, cover(glass));
        } else if (kind == 4) {   // キーの溝
            float d = rbox(q, b, 1.0 * unit);
            c += 0.3 * cover(abs(rbox(q - vec2(0, 0.15 * unit), b, 1.0 * unit)) - 0.1 * unit);
            c = mix(c, vec3(0.05, 0.052, 0.06) * (0.35 + 0.65 * clamp((q.y + b.y) / (2.5 * unit), 0.0, 1.0)), cover(d));
        } else if (kind == 2 || kind == 3) {
            float key = float(kind == 3);
            float r = mix(1.0, 0.55, key) * unit;
            vec2 down = vec2(0.0, press * 0.4 * unit);
            float side = rbox(q - vec2(0.0, 0.45 * unit), b, r);
            c *= 1.0 - 0.55 * inside * exp(-max(rbox(q - vec2(0.3, 1.0) * unit, b, r), 0.0) / (0.6 * unit));
            c = mix(c, mix(vec3(0.42, 0.40, 0.36), vec3(0.0), key), cover(side) * inside);
            q -= down;
            float d = rbox(q, b, r);
            vec3 cap;
            if (kind == 2) {      // 白い枠と、中の黒いゴム
                cap = bevel(q, b, r, 0.35 * unit, 1.0, vec3(0.95, 0.94, 0.91), 0.25);
                vec2 rubber = b - 0.6 * unit;
                vec3 dark = bevel(q, rubber, 0.6 * unit, 0.8 * unit, 0.6, vec3(0.12, 0.125, 0.14), 0.12);
                dark += tint * (state > 1.5 ? 0.0 : 0.14 + glow * 0.6) * exp(-dot(q / rubber, q / rubber) * 1.4);
                cap = mix(cap, dark, cover(rbox(q, rubber, 0.6 * unit)));
            } else {              // 半透明のキー。選んだキーは暗くなる
                vec3 base = state > 0.5 && state < 1.5 ? vec3(0.17, 0.18, 0.2) : vec3(0.86, 0.845, 0.81) - (q.y / b.y) * 0.07;
                cap = bevel(q, b, r, 0.55 * unit, 0.9, base, 0.3) + tint * glow * 0.45;
                cap += 0.06 * smoothstep(0.35, 0.0, abs(q.x / b.x + 0.55));
            }
            c = mix(c, cap, cover(d) * inside);
            if (kind == 3) {      // ランプ
                vec2 l = q - vec2(0.0, -b.y + 1.35 * unit);
                float lit = max(glow, state > 0.5 && state < 1.5 ? 0.85 : 0.0);
                vec3 lamp = mix(vec3(0.3, 0.13, 0.12), tint * 1.15, lit);
                lamp += 0.5 * exp(-dot(l - vec2(-0.15, -0.15) * unit, l - vec2(-0.15, -0.15) * unit) / (0.05 * unit * unit));
                c = mix(c, lamp, cover(length(l) - 0.55 * unit) * inside);
                c += tint * lit * 0.45 * exp(-max(length(l) - 0.5 * unit, 0.0) / (0.55 * unit)) * inside;
            }
        } else if (kind == 7) {   // 段を足す空きスロット
            float d = rbox(q, b - 0.15 * unit, 0.55 * unit);
            float dash = step(0.5, fract((p.x + p.y) / (1.1 * unit)));
            c = mix(c, vec3(0.42, 0.44, 0.48) + tint * glow, cover(abs(d) - 0.1 * unit) * dash * inside);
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
            c = mix(c, vec3(0.03), cover(rbox(q - vec2(0, radius * 0.66), vec2(0.13, 0.1) * radius, 1.0)));
            c += tint * (state > 0.5 ? 0.9 : glow) * exp(-abs(d - radius * 0.7) / (0.18 * unit));
        } else if (kind == 6) {   // 閉じるボタン
            c *= 1.0 - 0.45 * exp(-max(length(q - vec2(0.1, 0.4) * unit) - b.x, 0.0) / (0.4 * unit));
            c = mix(c, bevel(q, b, b.x, 0.6 * unit, 1.0, vec3(0.2, 0.21, 0.23), 0.4), cover(length(q) - b.x));
        }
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
    const tint = getComputedStyle(host).getPropertyValue("--tc").trim().match(/\w\w/g) ?? ["d9", "8f", "6b"];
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
