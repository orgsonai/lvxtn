#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 音の出だしで開く花火。種類は 18
// 0 菊、1 牡丹、2 冠（金のしだれ）、3 柳、4 椰子、5 千輪、6 芯入り、7 土星、8 ハート、9 星、10 蝶、
// 11 蜂、12 点滅、13 色の変わる菊、14 はじける星、15 笑顔、16 ナイアガラ、17 花束
float is(float kind, float n)
{
    return step(abs(kind - n), 0.5);
}

float spark(vec2 q, float big)
{
    return big / (dot(q, q) + big * 0.7);
}

float kindOf(float seed)
{
    return floor(fract(seed * 7.31 + hash(vec2(seed * 91.0, 3.0))) * 18.0);
}

vec3 burst(vec2 q, float t, float seed, float power)
{
    vec2 h = hash2(vec2(seed * 91.0, 3.0));
    vec2 h2 = hash2(vec2(seed * 57.0, 8.0));
    float kind = kindOf(seed);
    float slow = is(kind, 2.0) + is(kind, 3.0);          // 長く残って、しだれる
    float drawn = is(kind, 8.0) + is(kind, 9.0) + is(kind, 10.0) + is(kind, 15.0); // 形を描く
    float u = clamp(t / (2.0 + 0.9 * slow), 0.0, 1.0);
    if (t < 0.0 || u >= 1.0)
        return vec3(0.0);
    float size1 = (0.36 + 0.16 * h.y + 0.16 * power) * (1.0 + 0.15 * slow);
    if (dot(q, q) > 2.2 && kind != 16.0)
        return vec3(0.0);
    vec3 paint = tint(h.x * 2.6);
    vec3 other = tint(h.x * 2.6 + 0.9 + h2.x);
    vec3 gold = vec3(1.0, 0.70, 0.30);
    paint = mix(paint, gold, max(is(kind, 2.0), 0.8 * is(kind, 4.0)));
    paint = mix(paint, vec3(1.0, 0.35, 0.45), 0.7 * is(kind, 8.0));
    float fade = pow(1.0 - u, 1.3);

    if (kind > 15.5 && kind < 16.5) { // ナイアガラ。横に並んだ火が、滝のように落ちる
        float from = 0.0;
        float x = q.x * 30.0;
        float run = hash(vec2(floor(x), 2.0));
        float fall = from - q.y;
        float reach = min(t * (0.40 + 0.35 * run), 0.75);
        float line = exp(-pow((fract(x) - 0.5) * 3.4, 2.0));
        float grain = 0.45 + 0.55 * noise(vec2(floor(x) * 3.0, q.y * 26.0 + t * 24.0));
        float veil = step(0.0, fall) * smoothstep(reach, reach * 0.35, fall) * smoothstep(size.x / size.y * 0.8, size.x / size.y * 0.5, abs(q.x));
        veil *= 0.35 + 0.65 * exp(-fall * 2.5);
        return mix(gold, vec3(1.0, 0.95, 0.88), 0.55) * veil * line * grain * fade * 1.3;
    }

    float grow = 1.0 - pow(1.0 - min(u * 1.05, 1.0), 4.0);
    float open = size1 * grow;
    vec3 color = paint * exp(-length(q) * 5.5) * exp(-t * 9.0) * 1.8; // 開いた瞬間の光

    if (is(kind, 5.0) > 0.5) { // 千輪。小さな花が、遅れていくつも開く
        for (int k = 0; k < 8; ++k) {
            float n = float(k);
            vec2 g = hash2(vec2(n + 1.0, seed * 31.0));
            float a = (n + g.x * 0.7) / 8.0 * 2.0 * PI;
            vec2 o = q - vec2(cos(a), sin(a)) * open * (0.35 + 0.75 * g.y) + vec2(0.0, 0.10 * u * u);
            float late = t - 0.28 - 0.45 * g.x;
            float little = 0.13 * (1.0 - exp(-max(late, 0.0) * 5.0));
            float d = length(o);
            float s = atan(o.y, o.x) / (2.0 * PI) * 12.0;
            float side = (fract(s) - 0.5) / 12.0 * 2.0 * PI * d;
            color += tint(g.x * 3.0 + g.y) * (step(0.0, late) * spark(vec2(side, d - little), 0.00007) * exp(-max(late, 0.0) * 1.7) * 1.5
                                              + step(late, 0.0) * spark(o, 0.00004));
        }
        return color * smoothstep(1.0, 0.75, u);
    }

    // 重さで、先の方ほど下へ曲がる
    float droop = 0.13 + 0.62 * is(kind, 3.0) + 0.42 * is(kind, 2.0) + 0.24 * is(kind, 4.0) - 0.08 * drawn;
    float out1 = min(length(q) / size1, 3.0);
    q.y += droop * u * u * (0.25 + 0.75 * out1 * out1);
    q = mix(q, turn((h2.y - 0.5) * 0.7) * q, drawn);
    float d = length(q);
    float angle = atan(q.y, q.x);

    float outline = 1.0;
    if (is(kind, 8.0) > 0.5) {
        float s = sin(angle);
        outline = (2.0 - 2.0 * s + s * sqrt(abs(cos(angle))) / (s + 1.4)) * 0.36;
    } else if (is(kind, 9.0) > 0.5) {
        float s = abs(fract(angle / (2.0 * PI) * 5.0 - 0.25) - 0.5);
        outline = 0.46 / mix(0.46, 1.0, 1.0 - 2.0 * s);
    } else if (is(kind, 10.0) > 0.5) {
        outline = 0.28 + 0.85 * pow(abs(sin(angle * 2.0)), 0.7) * (0.80 + 0.35 * step(0.0, q.y));
    }

    float tail = 0.10 + 0.55 * is(kind, 0.0) + 0.55 * is(kind, 13.0) + 0.95 * slow + 0.90 * is(kind, 4.0) + 0.45 * is(kind, 17.0) + 0.25 * is(kind, 6.0);
    tail *= 1.0 - is(kind, 1.0) - drawn;
    float big = 0.00010 + 0.00010 * is(kind, 1.0) + 0.00012 * is(kind, 4.0) + 0.00004 * drawn;
    for (int k = 0; k < 3; ++k) {
        float n = float(k);
        float used = 1.0 - drawn * step(0.5, n);
        used *= 1.0 - is(kind, 4.0) * step(0.5, n);
        float count = mix(34.0 - n * 9.0, 11.0, is(kind, 4.0));
        count = mix(count, 46.0, drawn);
        float ring = 1.0 - n * 0.27;
        ring = mix(ring, 1.0 - 0.62 * step(0.5, n), is(kind, 6.0));   // 芯は小さく、間をあける
        ring = mix(ring, 0.62 - n * 0.16, is(kind, 7.0));             // 土星の玉
        float turns = angle / (2.0 * PI) * count + h.x * 5.0 * n;
        float slot = floor(turns);
        float r1 = hash(vec2(mod(slot, count), n + seed * 13.0));
        float wobble = is(kind, 11.0) * 0.55 * sin(t * (9.0 + 8.0 * r1) + r1 * 30.0);
        float together = is(kind, 17.0) * 0.32 * sin(slot * 2.1);     // 花束は、何本かずつ寄る
        float side = (fract(turns) - 0.5 + wobble * 0.6 + together) / count * 2.0 * PI * d;
        float reach = open * ring * outline * mix(0.86 + 0.24 * r1, 1.0, drawn);
        reach *= 1.0 + is(kind, 11.0) * 0.18 * sin(t * 11.0 + r1 * 20.0);
        float along = d - reach;
        vec2 o = vec2(side, along);
        float split = is(kind, 14.0) * smoothstep(0.30, 0.75, u) * 0.075; // 途中で 4 つにはじける
        o = mix(o, abs(o) - split * 0.7, step(0.001, split));
        float blink = 0.65 + 0.35 * sin(r1 * 40.0 + t * 18.0);
        blink = mix(blink, 2.2 * step(0.62, hash(vec2(slot + n * 50.0, floor(t * 13.0 + r1 * 4.0)))), is(kind, 12.0) * smoothstep(0.15, 0.3, u));
        vec3 ink = mix(paint, other, is(kind, 6.0) * step(0.5, n) + is(kind, 13.0) * smoothstep(0.28, 0.45, u) + 0.35 * step(1.5, n) * (1.0 - slow));
        ink = mix(ink, vec3(1.0), is(kind, 12.0) * 0.6);
        float trail = smoothstep(-tail * open - 0.01, 0.0, along) * step(along, 0.0) * exp(-abs(side) * mix(190.0, 90.0, is(kind, 4.0)));
        trail *= mix(1.0, 0.35 + 1.1 * hash(floor(vec2(d * 70.0 + t * 9.0, slot))), max(slow, is(kind, 4.0))); // 金の粉
        color += ink * used * fade * (spark(o, big) * blink * 1.5 + trail * tail * 1.1);
    }
    if (is(kind, 7.0) > 0.5) { // 土星の輪
        vec2 o = turn(0.5 + h2.x) * q;
        o.y *= 3.1;
        float s = atan(o.y, o.x) / (2.0 * PI) * 40.0;
        float r = length(o);
        color += other * fade * spark(vec2((fract(s) - 0.5) / 40.0 * 2.0 * PI * r, r - open * 1.15), 0.00016) * 1.6;
    }
    if (is(kind, 15.0) > 0.5) { // 笑顔の目と口
        vec2 e = vec2(abs(q.x) - open * 0.34, q.y - open * 0.28);
        color += other * fade * spark(e, 0.0007) * 1.3;
        float s = angle / (2.0 * PI) * 40.0;
        color += other * fade * smoothstep(-0.25, -0.45, q.y / max(d, 0.001)) * spark(vec2((fract(s) - 0.5) / 40.0 * 2.0 * PI * d, d - open * 0.60), 0.00012) * 1.6;
    }
    return color;
}

vec3 draw(vec2 p)
{
    vec3 color = mix(vec3(0.010, 0.012, 0.028), tint(0.5) * 0.05, smoothstep(0.2, -1.1, p.y));
    for (int i = 0; i < 8; ++i) {
        float age = i < 4 ? shots[0][i] : shots[1][i - 4];
        float code = i < 4 ? shots[2][i] : shots[3][i - 4];
        if (age < 0.0)
            continue;
        float seed = fract(code);
        float power = floor(code) / 9.0;
        vec2 h = hash2(vec2(seed * 71.0, 1.0));
        vec2 centre = vec2((h.x - 0.5) * 1.5 * size.x / size.y, 0.02 + 0.56 * h.y);
        centre = mix(centre, vec2(0.0, -0.22), is(kindOf(seed), 16.0)); // ナイアガラは、いつも低い所に横いっぱい
        float rise = clamp(age / 0.7, 0.0, 1.0);
        vec2 rocket = p - vec2(centre.x + 0.02 * sin(age * 22.0) * (1.0 - rise), mix(-1.1, centre.y, 1.0 - (1.0 - rise) * (1.0 - rise)));
        color += vec3(1.0, 0.80, 0.50) * step(age, 0.7) * step(rocket.y, 0.0) * exp(-abs(rocket.x) * 150.0) * smoothstep(-0.30, 0.0, rocket.y) * 0.7;
        color += burst(p - centre, age - 0.7, seed, power);
        color += tint(h.x * 2.6) * exp(-max(age - 0.7, 0.0) * 7.0) * step(0.7, age) * (0.03 + 0.05 * power); // 空が明るむ
    }
    return color;
}
