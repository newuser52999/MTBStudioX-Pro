layout(std140,binding=1) uniform Material {
    vec4 base;
    vec4 factors; // metal, roughness, normal scale, AO strength
    vec4 emission;
    vec4 flags;   // alpha mode, cutoff, two sided, receiver
} mat;
layout(binding=2) uniform sampler2D baseMap;

float coverage(float alpha) {
    if (mat.flags.z == 0 && !gl_FrontFacing) discard;
    if (mat.flags.x == 1 && alpha < mat.flags.y) discard;
    return mat.flags.x == 2 ? alpha : 1.0;
}
