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

// 高さのあるつまみ。斜め上から見るので、天面は height だけ上にずれ、側面に刻みが見える
vec3 knobAt(vec3 c, vec2 q, float r, float value, bool dark) {
    float height = r * 0.95;
    float ring = length(q) - r * 1.42;
    c = mix(c, GOLD * 0.92, cover(abs(ring + 0.12 * unit) - 0.14 * unit));
    c = mix(c, vec3(0.03), cover(length(q) - r * 1.18));
    c *= 1.0 - 0.6 * exp(-max(length((q - vec2(r * 0.3, r * 0.35)) * vec2(1.0, 0.85)) - r, 0.0) / (0.25 * r));
    // 胴: 根元の円から天面の円までをつないだ形
    float t = clamp(-q.y / height, 0.0, 1.0);
    float body = length(q + vec2(0.0, t * height)) - r;
    float around = asin(clamp(q.x / r, -1.0, 1.0));
    float ribs = 0.5 + 0.5 * cos(around * 22.0 + value * 30.0);
    float shade = 0.45 + 0.55 * cos(around + 0.5);
    vec3 side = dark ? vec3(0.05) + 0.16 * ribs * shade + 0.05 * shade
                     : mix(vec3(0.36, 0.33, 0.31), vec3(0.95, 0.92, 0.88), shade * (0.35 + 0.65 * ribs));
    float glow = dark ? 0.0 : exp(-pow((q.y - r * 0.35) / (0.7 * r), 2.0));
    side = mix(side, RED * (0.75 + 0.45 * ribs), glow * 0.28);
    c = mix(c, side, cover(body));
    // 天面
    vec2 top = q + vec2(0.0, height);
    float d = length(top) - r;
    vec3 cap = bevel(top, vec2(r), r, 0.28 * r, 1.0, dark ? vec3(0.09) : vec3(0.72, 0.68, 0.65), dark ? 0.25 : 0.6);
    if (!dark) cap = mix(cap, RED, 0.1 * exp(-dot(top, top) / (0.5 * r * r)));
    float a = radians(-135.0 + 270.0 * value);
    vec2 dir = vec2(sin(a), -cos(a));
    float along = clamp(dot(top, dir), r * 0.35, r * 0.9);
    cap = mix(cap, dark ? vec3(0.95) : vec3(0.12), cover(length(top - dir * along) - r * 0.09));
    c = mix(c, cap, cover(d));
    if (!dark) c += RED * 0.12 * exp(-max(length(q) - r, 0.0) / (0.4 * r)) * step(r, length(top));
    return c;
}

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
        } else if (kind == 4) {   // キーの受け皿(金の縁と、乳白の台)
            float d = rbox(q, b, 1.0 * unit);
            c = mix(c, vec3(0.03), cover(d - 0.35 * unit));
            c = mix(c, vec3(0.86, 0.83, 0.74) - 0.06 * clamp(q.y / b.y, -1.0, 1.0), cover(d));
            c *= 1.0 - 0.3 * cover(d) * exp(d / (0.7 * unit));
        } else if (kind == 2) {   // 白い枠の四角いボタン。下から橙に光る
            float r = 0.7 * unit;
            vec2 down = vec2(0.0, press * 0.4 * unit);
            float side = rbox(q - vec2(0.0, 0.6 * unit), b, r);
            float lit = max(press, state);
            c += RED * lit * 0.55 * exp(-max(rbox(q - vec2(0.0, 0.7 * unit), b, r), 0.0) / (0.9 * unit));
            c *= 1.0 - 0.5 * exp(-max(rbox(q - vec2(0.3, 1.1) * unit, b, r), 0.0) / (0.6 * unit));
            c = mix(c, mix(vec3(0.55, 0.52, 0.48), RED, lit), cover(side));
            q -= down;
            vec3 cap = bevel(q, b, r, 0.35 * unit, 1.0, vec3(0.95, 0.94, 0.91), 0.25);
            vec2 face = b - 0.6 * unit;
            vec3 pad = bevel(q, face, 0.4 * unit, 0.5 * unit, 0.5, vec3(0.53, 0.54, 0.55), 0.1);
            cap = mix(cap, mix(pad, vec3(1.0, 0.62, 0.45), lit * 0.8), cover(rbox(q, face, 0.4 * unit)));
            c = mix(c, cap, cover(rbox(q, b, r)));
        } else if (isKey) {       // 平らな半透明のキーと、赤いランプ
            float r = 0.35 * unit;
            q.y -= press * 0.25 * unit;
            float d = rbox(q, b, r);
            c *= 1.0 - 0.3 * inside * exp(-max(rbox(q - vec2(0.0, 0.4) * unit, b, r), 0.0) / (0.35 * unit));
            vec3 cap = kind == 11 ? vec3(0.075, 0.072, 0.072) : vec3(0.6, 0.61, 0.6);
            cap += 0.05 * (1.0 - q.y / b.y) + 0.12 * cover(abs(d + 0.12 * unit) - 0.06 * unit);
            cap = mix(cap, RED, glow * 0.6);
            c = mix(c, cap, cover(d) * inside);
            if (state > 0.5) c = mix(c, RED, cover(abs(d) - 0.14 * unit) * inside);
            vec2 l = q - vec2(0.0, -b.y + 1.5 * unit);
            float lit = max(glow, state > 0.5 ? 1.0 : 0.25);
            c = mix(c, mix(vec3(0.3, 0.08, 0.05), vec3(1.0, 0.55, 0.35), lit), cover(length(l) - 0.48 * unit) * inside);
            c += RED * lit * 0.55 * exp(-max(length(l) - 0.4 * unit, 0.0) / (0.6 * unit)) * inside;
        } else if (kind == 7) {   // 段を足す場所と空き
            c = mix(c, c * 0.88, cover(rbox(q, b, 0.35 * unit)) * inside);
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
            if (length(q) < b.x * 3.0) c = knobAt(c, q - vec2(0.0, b.y * 0.22), b.x * 0.66, state, kind == 9);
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
