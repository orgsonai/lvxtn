#version 440
#extension GL_GOOGLE_include_directive : require

// color.frag と同じ計算の後に、色の変換表（.cube）を通す
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float power;
    mat4 adjust;
    vec4 tones;
    float lutSize;
};
layout(binding = 1) uniform sampler2D source;
layout(binding = 2) uniform sampler2D lut; // 青ごとの正方形を、横に並べた絵

vec3 slice(vec3 place, float blue)
{
    return texture(lut, vec2((blue * lutSize + place.r + 0.5) / (lutSize * lutSize), (place.g + 0.5) / lutSize)).rgb;
}

#include "tone.glsl"

void main()
{
    vec4 pixel = texture(source, qt_TexCoord0);
    vec3 color = pixel.a > 0.0 ? pixel.rgb / pixel.a : vec3(0.0);
    color = clamp((adjust * vec4(spread(color, tones), 1.0)).rgb, 0.0, 1.0);
    color = enrich(pow(color, vec3(power)), tones);
    // 赤と緑の間は GPU が混ぜる。青は隣の正方形なので、ここで混ぜる
    vec3 place = color * (lutSize - 1.0);
    float blue = min(floor(place.b), lutSize - 2.0);
    color = mix(slice(place, blue), slice(place, blue + 1.0), place.b - blue);
    fragColor = vec4(color * pixel.a, pixel.a) * qt_Opacity;
}
