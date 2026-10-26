// The tone mapping `neutral` of 3D views: the neutral curve, which keeps the colors of base colors under a light of 1.
@include haylen/output3d.glsl

@fs neutral_fs
@include_block haylen_output3d_fragment

vec3 haylen_tone_map(vec3 light) {
    return haylen_neutral(light);
}

@include_block haylen_output3d_main
@end

@program neutral haylen_output3d_vs neutral_fs
