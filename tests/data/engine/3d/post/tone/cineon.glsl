// The tone mapping `cineon` of 3D views: the filmic curve of Cineon on each channel.
@include haylen/3d/output3d.glsl

@fs cineon_fs
@include_block haylen_output3d_fragment

vec3 haylen_tone_map(vec3 light) {
    return haylen_cineon(light, display.x);
}

@include_block haylen_output3d_main
@end

@program cineon haylen_output3d_vs cineon_fs
