// The attributes of the instances of 3D, up to 8 vectors that each mesh instance, or each copy of a batch, holds besides its tint and its custom data, for the shaders that need more numbers for each copy than those give. A surface shader includes this file after `haylen/3d/surface3d.glsl` and pastes the block `haylen_attributes3d` into its `surface_vertex` with `@include_block haylen_attributes3d`, and a raw shader includes it after `haylen/3d/raw3d.glsl` and pastes the block after `haylen_raw3d_vertex`, whose `haylen_raw_model` it calls before it reads an attribute. The vertex stage hands what the fragments need over, such as in `custom0` of a surface.
@block haylen_attributes3d
// The attributes of every instance of the world, one texel each, which the renderer binds here. The shader of a deformed mesh reads them through the sampler of single texels of the deformations.
@sample_type haylen_instance_attributes unfilterable_float
layout(binding=22) uniform texture2D haylen_instance_attributes;
#if defined(HAYLEN_SKIN) || defined(HAYLEN_MORPH) || defined(HAYLEN_PRESKINNED)
#define haylen_attributes_sampler haylen_deform_sampler
#else
@sampler_type haylen_attributes_sampler nonfiltering
layout(binding=10) uniform sampler haylen_attributes_sampler;
#endif

// The attribute of the instance or the copy at a place from 0 on, or zeros past the last one it holds.
vec4 haylen_instance_attribute(int place) {
    if (place < 0 || place >= int(haylen_instance_links.z)) {
        return vec4(0.0);
    }

    int texel = int(haylen_instance_links.y) + place;
    return texelFetch(sampler2D(haylen_instance_attributes, haylen_attributes_sampler), ivec2(texel & 1023, texel >> 10), 0);
}
@end
