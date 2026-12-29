// The occlusion of the anchors that place GUIs over a 3D view. The program `anchor3d_visibility` measures, into one texel of an image for each anchor, the share of the points around the anchor where the depth of the view sees past it, of which a point outside the view counts as unseen, and writes 1 into alpha, so a read of the image tells a measured texel from one that holds nothing.
@include haylen/screen.glsl
@include haylen/3d/view3d.glsl

@fs anchor3d_visibility_fs
// The anchor: its point in the space of the camera and 1 while it lies in front of the camera. The occlusion: the radius in pixels of the points that it reads, the depth that the depth image holds where no surface drew, and the share of the distance of the anchor by which a surface may lie in front of it without covering it. The numbers of the view that turn a point into a pixel and a depth into a distance.
layout(binding=0) uniform anchor3d_visibility_params {
    vec4 anchor;
    vec4 occlusion;
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
};
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform texture2D depth_image;
layout(binding=0) uniform sampler depth_sampler;

out vec4 frag_color;

@include_block haylen_view3d

// The view sees none of an anchor behind the camera, and none of the points of the patch that fall outside the view, so an anchor out of sight reads unseen.
void main() {
    vec2 pixel = haylen_view_pixel(anchor.xyz, view_size, view_projection, view_offsets);
    float reach = -anchor.z * (1.0 - occlusion.z);
    float seen = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            ivec2 at = ivec2(floor(pixel + vec2(float(x), float(y)) * occlusion.x * 0.5));
            if (anchor.w > 0.5 && all(greaterThanEqual(at, ivec2(0))) && all(lessThan(at, ivec2(view_size.xy)))) {
                float depth = texelFetch(sampler2D(depth_image, depth_sampler), at, 0).r;
                bool past = depth == occlusion.y || haylen_view_distance(depth, view_size, view_offsets, view_depth) >= reach;
                seen += past ? 1.0 : 0.0;
            }
        }
    }
    frag_color = vec4(seen / 25.0, 0.0, 0.0, 1.0);
}
@end

@program anchor3d_visibility screen_vs anchor3d_visibility_fs
