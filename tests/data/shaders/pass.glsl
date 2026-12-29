// What a fragment stage reads of the pass that it draws in: the colors that its attachments hold at the pixel and the frames of a stream.
@feature video PASS_VIDEO
@feature samples PASS_SAMPLES

@vs pass_vs
out vec2 uv;

void main() {
    vec2 corner = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    uv = corner;
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
@end

@fs weigh_fs
@requires tileread
#ifdef PASS_SAMPLES
layout(input_attachment_index=0, binding=0) uniform subpassInputMS light;
#else
layout(input_attachment_index=0, binding=0) uniform subpassInput light;
layout(input_attachment_index=1, binding=1) uniform usubpassInput marks;
#endif
out vec4 frag_color;

void main() {
#ifdef PASS_SAMPLES
    vec4 color = subpassLoad(light, gl_SampleID);
#else
    vec4 color = subpassLoad(light) + float(subpassLoad(marks).x);
#endif
    frag_color = vec4(color.rgb / (1.0 + max(color.r, max(color.g, color.b))), color.a);
}
@end

@fs video_fs
#ifdef PASS_VIDEO
layout(binding = 0, chroma = 1, conversion = 2) uniform textureFrame video;
#else
layout(binding=0) uniform texture2D still;
#endif
layout(binding=0) uniform sampler video_sampler;
in vec2 uv;
out vec4 frag_color;

void main() {
#ifdef PASS_VIDEO
    frag_color = haylen_sampleFrame(video, video_sampler, uv);
#else
    frag_color = texture(sampler2D(still, video_sampler), uv);
#endif
}
@end

@program pass_weigh pass_vs weigh_fs
@program pass_video pass_vs video_fs
@variants pass_weigh [samples]
@variants pass_video [video]
