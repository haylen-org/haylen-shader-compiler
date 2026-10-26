// Draws what a distance field of the shapes of a scene shows over its area: the shadows that the shapes cast from a light, a glow around them, an outline along their edges and a fill inside them, each over the one before. The program compiles as `field`, and as `field_shadowed` with `HAYLEN_FIELD_SHADOW` for the draws with a light, since a modest GPU pays for the march toward the light that a branch guards even where it skips it.
@include haylen/output.glsl

@feature shadowed HAYLEN_FIELD_SHADOW
@feature lit HAYLEN_LIT

@vs field_vs
layout(binding=0) uniform field_vs_params {
    mat4 view_projection;
    // Area: the world rectangle of the field, xy its top-left corner and zw its size.
    vec4 area;
    // Field: x is 1 when the blend mode of the draw expects colors premultiplied by their alpha.
    vec4 field;
};

in vec2 corner;
out vec2 field_uv;
flat out float haylen_output_premultiply;
out vec2 haylen_output_point;

void main() {
    haylen_output_premultiply = field.x;
    haylen_output_point = area.xy + corner * area.zw;
    gl_Position = view_projection * vec4(haylen_output_point, 0.0, 1.0);
    field_uv = corner;
}
@end

@fs field_fs
layout(binding=1) uniform field_fs_params {
    vec4 fill;
    vec4 outline_color;
    vec4 glow_color;
    vec4 shadow_color;
    // Sizes: x is the outline width and y the glow radius, in the units of the field, and z the softness of the shadows.
    vec4 sizes;
    // Light: xy is where the light stands, in the units of the field, and zw the size of a cell of the field.
    vec4 light;
    // Area: the world rectangle of the field, xy its top-left corner and zw its size.
    vec4 field_area;
};
layout(binding=0) uniform texture2D field_texture;
layout(binding=0) uniform sampler field_sampler;

in vec2 field_uv;

@include_block haylen_output

// The field has a single level, which the march reads inside a loop without slopes.
float field_distance(vec2 uv) {
    return textureLod(sampler2D(field_texture, field_sampler), uv, 0.0).r;
}

// Lays a color of straight alpha over another one.
vec4 field_over(vec4 top, vec4 bottom) {
    float alpha = top.a + bottom.a * (1.0 - top.a);
    if (alpha <= 0.0) {
        return vec4(0.0);
    }
    vec3 color = (top.rgb * top.a + bottom.rgb * bottom.a * (1.0 - top.a)) / alpha;
    return vec4(color, alpha);
}

#ifdef HAYLEN_FIELD_SHADOW
// Marches from the point toward the light, each step as long as the distance to the nearest shape, and keeps how near the ray passed a shape against how far it went, so a shape far from the point casts a softer edge. It returns how much of the light the shapes hide.
float field_shadow(vec2 point, float start) {
    vec2 toward = light.xy - point;
    float reach = length(toward);
    if (reach < 0.0001) {
        return 0.0;
    }

    vec2 direction = toward / reach;
    float least = 0.5 * min(light.z, light.w);
    float travelled = max(start, least);
    float lit = 1.0;
    for (int index = 0; index < 48; ++index) {
        if (travelled >= reach) {
            break;
        }
        float gap = field_distance((point + direction * travelled - field_area.xy) / field_area.zw);
        if (gap <= 0.0) {
            lit = 0.0;
            break;
        }
        lit = min(lit, sizes.z * gap / travelled);
        travelled += max(gap, least);
    }
    return 1.0 - clamp(lit, 0.0, 1.0);
}
#endif

void main() {
    float gap = field_distance(field_uv);
    float edge = max(fwidth(gap) * 0.5, 0.0001);
    float outside = smoothstep(-edge, edge, gap);
    vec4 result = vec4(0.0);
#ifdef HAYLEN_FIELD_SHADOW
    float shade = gap > 0.0 ? field_shadow(haylen_output_point, gap) : 0.0;
    result = vec4(shadow_color.rgb, shadow_color.a * shade * outside);
#endif
    float glow = sizes.y > 0.0 ? 1.0 - smoothstep(0.0, sizes.y, gap) : 0.0;
    result = field_over(vec4(glow_color.rgb, glow_color.a * glow * glow * outside), result);
    float band = sizes.x > 0.0 ? outside * (1.0 - smoothstep(sizes.x - edge, sizes.x + edge, gap)) : 0.0;
    result = field_over(vec4(outline_color.rgb, outline_color.a * band), result);
    result = field_over(vec4(fill.rgb, fill.a * (1.0 - outside)), result);
    haylen_output(result);
}
@end

@program field field_vs field_fs
@variants field [shadowed] [lit]
