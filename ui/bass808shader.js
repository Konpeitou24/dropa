"use strict";

// 808パネルの立体を描くシェーダー。単位は筐体の寸法(720×300、中心が原点、y は上、z は手前)。
// ほぼ正面からで、厚みがわずかに見える平行投影なので、高さ z の点は画面上で TILT×z だけ上にずれる
const BASS_TILT = 0.09;
const bassVertex = `#version 300 es
void main() { gl_Position = vec4((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1, 0, 1); }`;

const bassFragment = `#version 300 es
precision highp float;
uniform vec2 size;
uniform float knob[5];
uniform float press, led;
uniform sampler2D print;
out vec4 color;

const float TILT = ${BASS_TILT};
const vec3 SUN = normalize(vec3(-0.45, 0.62, 0.64));

float rbox(vec3 p, vec3 b, float r) { vec3 q = abs(p) - b + r; return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0) - r; }
float cyl(vec3 p, float radius, float h, float r) { vec2 d = vec2(length(p.xy) - radius, abs(p.z) - h) + r; return min(max(d.x, d.y), 0.0) + length(max(d, 0.0)) - r; }
float angleOf(float v) { return radians(-135.0 + 270.0 * v); }

// x: 距離 / y: 材質 (1 面 2 木 3 つまみの根元 4 胴 5 天面 6 ねじ 7 ゴム 8 LED)
vec2 pick(vec2 a, float d, float m) { return d < a.x ? vec2(d, m) : a; }

vec2 scene(vec3 p) {
    float face = rbox(p - vec3(0, 0, -20), vec3(336, 142, 20), 5.0);
    face = max(face, -rbox(p - vec3(150, 106, 1), vec3(102, 21, 7), 4.0));   // 画面のくぼみ
    for (int i = 0; i < 4; i++) {
        vec2 at = vec2(i < 2 ? -318 : 318, (i & 1) == 0 ? 124 : -124);
        face = max(face, -cyl(p - vec3(at, 0), 10.0, 3.0, 1.0));
    }
    vec2 hit = vec2(face, 1.0);
    hit = pick(hit, rbox(vec3(abs(p.x) - 348.0, p.y, p.z + 14.0), vec3(11, 147, 26), 9.0), 2.0);
    vec3 s = vec3(abs(p.x) - 318.0, abs(p.y) - 124.0, p.z + 1.0);
    float screw = max(length(s - vec3(0, 0, -7)) - 10.5, cyl(s, 7.5, 5.0, 0.5));
    float turn = p.x * p.y > 0.0 ? 0.5 : -0.9;
    vec2 slot = mat2(cos(turn), -sin(turn), sin(turn), cos(turn)) * s.xy;
    float groove = rbox(vec3(slot, s.z - 2.5), vec3(9, 1.3, 2.5), 0.3);
    if (p.x > 0.0 && p.y > 0.0) {   // 右上は閉じるボタン: 十字の溝を斜めに切って × に見せる
        vec2 x = mat2(0.7071, -0.7071, 0.7071, 0.7071) * s.xy;
        groove = min(rbox(vec3(x, s.z - 2.5), vec3(5.6, 1.5, 3.0), 0.5), rbox(vec3(x.yx, s.z - 2.5), vec3(5.6, 1.5, 3.0), 0.5));
    }
    hit = pick(hit, max(screw, -groove), 6.0);

    int i = int(clamp(floor((p.x + 250.0) / 112.0 + 0.5), 0.0, 4.0));
    vec3 k = p - vec3(-250.0 + 112.0 * float(i), -16.0, 0.0);
    float a = atan(k.x, k.y) - angleOf(knob[i]);
    hit = pick(hit, cyl(k - vec3(0, 0, 4), 43.0 - clamp(k.z - 3.0, 0.0, 5.0), 5.0, 2.0), 3.0);
    float flute = 1.5 * smoothstep(-0.5, 0.5, cos(a * 28.0)) * smoothstep(12.0, 16.0, k.z);
    float body = cyl(k - vec3(0, 0, 22), 33.0 - flute - max(k.z - 10.0, 0.0) * 0.09, 17.0, 3.5);
    hit = pick(hit, body * 0.8, 4.0);
    hit = pick(hit, cyl(k - vec3(0, 0, 40), 25.0, 2.5, 1.8), 5.0);

    float top = 17.0 - 9.0 * press;
    hit = pick(hit, rbox(p - vec3(296, -16, top - 14.0), vec3(19, 46, 14), 7.0), 7.0);
    hit = pick(hit, length(p - vec3(274, 106, -2)) - 7.5, 8.0);
    return hit;
}

vec3 normalAt(vec3 p) {
    const vec2 h = vec2(0.35, -0.35);
    return normalize(h.xyy * scene(p + h.xyy).x + h.yyx * scene(p + h.yyx).x + h.yxy * scene(p + h.yxy).x + h.xxx * scene(p + h.xxx).x);
}

float shadow(vec3 p) {
    float light = 1.0, t = 1.5;
    for (int i = 0; i < 40 && t < 140.0; i++) {
        float d = scene(p + SUN * t).x;
        light = min(light, 7.0 * d / t);
        if (light < 0.01) break;
        t += clamp(d, 1.0, 12.0);
    }
    return clamp(light, 0.0, 1.0);
}

float occlusion(vec3 p, vec3 n) {
    float sum = 0.0;
    for (int i = 1; i <= 4; i++) { float h = float(i) * 3.5; sum += (h - scene(p + n * h).x) / h; }
    return clamp(1.0 - sum * 0.28, 0.0, 1.0);
}

float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    vec4 h = fract(sin(vec4(dot(i, vec2(127.1, 311.7)), dot(i + vec2(1, 0), vec2(127.1, 311.7)), dot(i + vec2(0, 1), vec2(127.1, 311.7)), dot(i + vec2(1, 1), vec2(127.1, 311.7)))) * 43758.5453);
    return mix(mix(h.x, h.y, f.x), mix(h.z, h.w, f.x), f.y);
}

// まわりの部屋: 上の大きな照明と、横の細い照明
vec3 room(vec3 r) {
    vec3 c = mix(vec3(0.05, 0.05, 0.07), vec3(0.42, 0.45, 0.52), smoothstep(-0.4, 0.9, r.y));
    c += vec3(1.5, 1.45, 1.38) * smoothstep(0.16, 0.0, abs(r.y - 0.55)) * smoothstep(0.85, 0.2, abs(r.x + 0.1));
    c += vec3(0.55, 0.62, 0.8) * smoothstep(0.12, 0.0, abs(r.x - 0.7));
    return c;
}

vec3 shade(vec3 p, vec3 view) {
    vec2 hit = scene(p);
    int m = int(hit.y);
    vec3 n = normalAt(p);
    vec3 base = vec3(0.1);
    float metal = 0.0, gloss = 30.0, shine = 0.25;
    vec3 glow = vec3(0.0);
    vec2 uv = vec2(p.x / 720.0 + 0.5, 0.5 - p.y / 300.0);
    vec4 ink = texture(print, uv);
    ink.rgb = pow(ink.rgb, vec3(1.9));  // 印字の色は、画面に出る色のまま指定できるようにする

    if (m == 1) {
        float brush = noise(vec2(p.x * 0.035, p.y * 1.7)) * 0.6 + noise(vec2(p.x * 0.2, p.y * 3.9)) * 0.4;
        base = vec3(0.105, 0.11, 0.125) * (0.78 + 0.45 * brush);
        metal = 0.4; gloss = 22.0; shine = 0.3;
        if (abs(p.x - 150.0) < 103.0 && abs(p.y - 106.0) < 22.0 && p.z < -3.0) {
            float scan = 0.88 + 0.12 * sin(p.y * 3.1);
            base = vec3(0.012, 0.035, 0.025); metal = 0.0; shine = 0.0;
            glow = vec3(0.002, 0.009, 0.006) + ink.rgb * ink.a * 1.15 * scan;
        } else if (n.z > 0.9) {
            base = mix(base, ink.rgb, ink.a);
            metal *= 1.0 - ink.a; shine *= 1.0 - 0.7 * ink.a;
        }
    } else if (m == 2) {
        float ring = noise(vec2(p.x * 0.11 + noise(p.yz * 0.02) * 3.0, p.y * 0.012));
        base = mix(vec3(0.13, 0.055, 0.022), vec3(0.4, 0.2, 0.085), smoothstep(0.25, 0.8, fract(ring * 5.0))) * (0.85 + 0.3 * noise(p.xy * vec2(1.1, 0.06)));
        gloss = 60.0; shine = 0.5;
    } else if (m == 3) { base = vec3(0.028); gloss = 40.0; shine = 0.45; }
    else if (m == 4) { base = vec3(0.038, 0.04, 0.045); gloss = 24.0; shine = 0.6; }
    else if (m == 5 || m == 6) {
        int i = int(clamp(floor((p.x + 250.0) / 112.0 + 0.5), 0.0, 4.0));
        vec2 c = m == 5 ? p.xy - vec2(-250.0 + 112.0 * float(i), -16.0) : p.xy - vec2(sign(p.x) * 318.0, sign(p.y) * 124.0);
        float rings = noise(vec2(length(c) * 1.9, 3.0));
        base = vec3(0.62, 0.64, 0.68) * (0.82 + 0.3 * rings);
        metal = 1.0; gloss = 18.0; shine = 0.5;
        if (m == 5) {
            // 回転切削の金属は、光が扇形に伸びる
            float fan = pow(abs(dot(normalize(c + 0.001), normalize(vec2(-0.55, 0.83)))), 6.0);
            base *= 0.7 + 0.75 * fan;
            float a = angleOf(knob[i]);
            vec2 dir = vec2(sin(a), cos(a));
            float along = dot(c, dir), across = abs(dot(c, vec2(dir.y, -dir.x)));
            float line = smoothstep(2.9, 2.1, across) * smoothstep(6.0, 8.0, along) * smoothstep(24.0, 22.5, along);
            base = mix(base, vec3(0.95, 0.17, 0.01), line);
            metal *= 1.0 - line;
        }
    } else if (m == 7) {
        base = vec3(0.86, 0.17, 0.03) * (0.93 + 0.14 * noise(p.xy * 0.7));
        gloss = 14.0; shine = 0.3;
    } else if (m == 8) {
        base = vec3(0.12, 0.012, 0.006); gloss = 90.0; shine = 1.0;
        glow = vec3(1.0, 0.16, 0.04) * led * 1.4;
    }

    float sun = max(dot(n, SUN), 0.0), lit = shadow(p + n * 0.6), ao = occlusion(p, n);
    vec3 r = reflect(view, n);
    vec3 diffuse = base * (sun * lit * vec3(1.55, 1.48, 1.38) + (0.32 + 0.28 * n.y) * ao * vec3(0.75, 0.8, 0.95) + 0.12 * ao);
    vec3 metallic = base * room(r) * ao * (0.55 + 0.45 * lit);
    vec3 result = mix(diffuse, metallic, metal);
    result += shine * pow(max(dot(r, SUN), 0.0), gloss) * lit * vec3(1.0, 0.97, 0.92);
    result += shine * 0.14 * room(r) * pow(1.0 - max(dot(n, -view), 0.0), 3.0) * ao;
    // 面の上の光のむら(左上が明るい)
    result *= 1.08 - 0.3 * length((p.xy - vec2(-180, 110)) / vec2(900, 420));
    return result + glow;
}

void main() {
    vec3 view = normalize(vec3(0.0, TILT, -1.0));
    vec2 at = (gl_FragCoord.xy / size - 0.5) * vec2(720.0, 300.0);
    vec3 origin = vec3(at.x, at.y - TILT * 90.0, 90.0);
    float t = 30.0;
    for (int i = 0; i < 110; i++) {
        vec3 p = origin + view * t;
        float d = scene(p).x;
        if (d < 0.12) {
            vec3 c = shade(p, view);
            c = c / (1.0 + max(c - 0.8, 0.0) * 0.8);
            color = vec4(pow(c, vec3(1.0 / 1.9)) + (noise(gl_FragCoord.xy) - 0.5) / 160.0, 1.0);
            return;
        }
        t += d * 0.85;
        if (t > 170.0) break;
    }
    color = vec4(0.0);
}`;

// canvas に描く準備。WebGL2 が使えない時は null
function createBassRenderer(canvas, print) {
  const gl = canvas.getContext("webgl2", { preserveDrawingBuffer: true, premultipliedAlpha: true });
  if (!gl) return null;
  const program = gl.createProgram();
  for (const [type, source] of [[gl.VERTEX_SHADER, bassVertex], [gl.FRAGMENT_SHADER, bassFragment]]) {
    const shader = gl.createShader(type);
    gl.shaderSource(shader, source);
    gl.compileShader(shader);
    if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) console.error(gl.getShaderInfoLog(shader));
    gl.attachShader(program, shader);
  }
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program, gl.LINK_STATUS)) return null;
  gl.useProgram(program);
  const uniform = Object.fromEntries(["size", "knob", "press", "led"].map((name) => [name, gl.getUniformLocation(program, name)]));
  gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  return {
    upload: () => gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, print),
    // region は筐体の寸法での [左, 下, 幅, 高さ]。変わった所だけ描き直す
    draw({ knobs, press, led }, region) {
      gl.viewport(0, 0, canvas.width, canvas.height);
      if (region) {
        const sx = canvas.width / 720, sy = canvas.height / 300;
        gl.enable(gl.SCISSOR_TEST);
        gl.scissor(Math.floor((region[0] + 360) * sx), Math.floor((region[1] + 150) * sy), Math.ceil(region[2] * sx), Math.ceil(region[3] * sy));
      } else gl.disable(gl.SCISSOR_TEST);
      gl.uniform2f(uniform.size, canvas.width, canvas.height);
      gl.uniform1fv(uniform.knob, knobs);
      gl.uniform1f(uniform.press, press);
      gl.uniform1f(uniform.led, led);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
    },
  };
}
