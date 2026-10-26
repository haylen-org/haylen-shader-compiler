// The tone mapping `aces` of 3D views: the fit of the transforms of ACES, which works in the primaries of ACES, so it takes the light of the output back to sRGB and its colors on to the output.
@include haylen/3d/output3d.glsl

@fs aces_fs
@include_block haylen_output3d_fragment

vec3 haylen_tone_map(vec3 light) {
    return haylen_to_output(haylen_aces(haylen_from_output(light), display.x));
}

@include_block haylen_output3d_main
@end

@program aces haylen_output3d_vs aces_fs
