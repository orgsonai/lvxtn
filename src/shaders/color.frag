#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float power;
    mat4 adjust;
};
layout(binding = 1) uniform sampler2D source;

void main()
{
    vec4 pixel = texture(source, qt_TexCoord0);
    // 透けている所は、色に透け具合が掛けてある。外してから計算する
    vec3 color = pixel.a > 0.0 ? pixel.rgb / pixel.a : vec3(0.0);
    color = clamp((adjust * vec4(color, 1.0)).rgb, 0.0, 1.0);
    color = pow(color, vec3(power));
    fragColor = vec4(color * pixel.a, pixel.a) * qt_Opacity;
}
