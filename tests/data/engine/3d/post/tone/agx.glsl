// The tone mapping `agx` of 3D views: the curve of AgX with the look of the camera, which works in the primaries of Rec. 2020, so it takes the light of the output back to sRGB and its colors on to the output.
@include haylen/3d/output3d.glsl

@fs agx_fs
@include_block haylen_output3d_fragment

vec3 haylen_tone_map(vec3 light) {
    return haylen_to_output(haylen_agx(haylen_from_output(light), look_slope, look_power, display.x));
}

@include_block haylen_output3d_main
@end

@program agx haylen_output3d_vs agx_fs
