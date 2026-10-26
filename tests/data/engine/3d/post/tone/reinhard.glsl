// The tone mapping `reinhard` of 3D views: the extended curve of Reinhard on each channel, with the white point of the camera.
@include haylen/3d/output3d.glsl

@fs reinhard_fs
@include_block haylen_output3d_fragment

vec3 haylen_tone_map(vec3 light) {
    return haylen_reinhard(light, grade_blue.a, display.x);
}

@include_block haylen_output3d_main
@end

@program reinhard haylen_output3d_vs reinhard_fs
