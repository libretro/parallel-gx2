#version 450
#extension GL_ARB_shading_language_420pack: enable
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 oColour;
layout(binding = 0) uniform sampler2D uTex;
void main()
{
    oColour = texture(uTex, vUv);
}
