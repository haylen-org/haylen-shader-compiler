// The passes of the effects of a 3D view of two eyes, which draw both eyes at once in a pass of two views into images that are arrays of two layers, the first eye in the first layer. A source includes this file, declares its programs with the vertex stage `stereo3d_vs` in place of `screen_vs` and the feature `stereo` in its variants, and pastes `haylen_stereo3d` into its fragment stage, whose names read the image of the eye that a pixel belongs to: `haylen_layer_texture` declares an image of the view, `haylen_layer_sampler` makes the sampler that reads it, `haylen_layer_point` turns a point of the image into the point of the layer of the eye, `haylen_layer_texel` does the same for a texel, and `haylen_eye` is the eye, 0 or 1, which picks the values of the eye from the arrays of a uniform block. Without `stereo` they read plain images and the eye is 0.
@include haylen/screen.glsl

@feature stereo HAYLEN_STEREO

@vs stereo3d_vs
@requires multiview feature=stereo
@include_block haylen_screen_corner

#ifdef HAYLEN_STEREO
flat out int haylen_view_eye;
#endif

void main() {
    haylen_screen_place();
#ifdef HAYLEN_STEREO
    haylen_view_eye = int(gl_ViewIndex);
#endif
}
@end

@block haylen_stereo3d
#ifdef HAYLEN_STEREO
flat in int haylen_view_eye;
#define haylen_eye haylen_view_eye
#define haylen_layer_texture texture2DArray
#define haylen_layer_sampler sampler2DArray
#define haylen_layer_point(point) vec3(point, float(haylen_view_eye))
#define haylen_layer_texel(texel) ivec3(texel, haylen_view_eye)
#else
#define haylen_eye 0
#define haylen_layer_texture texture2D
#define haylen_layer_sampler sampler2D
#define haylen_layer_point(point) (point)
#define haylen_layer_texel(texel) (texel)
#endif
@end
