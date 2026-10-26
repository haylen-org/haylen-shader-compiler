// Converts a frame of a stream, such as a frame of a camera or of a video that a plugin hands the engine in a buffer of the platform, into an image of the engine over the whole viewport, which the renderers then sample as any other texture.
@include haylen/screen.glsl

@fs stream_fs
layout(binding=0, chroma=1, conversion=0) uniform textureFrame stream_frame;
layout(binding=0) uniform sampler stream_sampler;

in vec2 uv;
out vec4 frag_color;

void main() {
    frag_color = haylen_sampleFrame(stream_frame, stream_sampler, uv);
}
@end

@program stream screen_vs stream_fs
