// The view of one eye of the stereo layout `lenses`, which the lens of a phone viewer magnifies: each pixel of the display shows the light that its point of the lens bends to the eye, so the picture that reaches the eye is straight again, and the red and the blue of the point follow the way that the lens bends them.
@include haylen/screen.glsl

@fs lens3d_fs
// The tangents of the angles from the axis of the lens: of the left top corner of the display area and of its whole size, both as the display lies without the lens, and of the left top corner of the image of the eye and of its size, as the eye sees them through the lens. Then the two factors of the distortion and the share that the lens bends red and blue more than green.
layout(binding=0) uniform lens3d_params {
    vec4 display;
    vec4 image;
    vec4 lens;
};
layout(binding=0) uniform texture2D eye_image;
layout(binding=0) uniform sampler eye_sampler;

in vec2 uv;
out vec4 frag_color;

// The place in the image of the eye of the light that a point of the display shows, bent by the share of its color.
vec2 seen_at(vec2 point, float share) {
    return (point * (1.0 + share) - image.xy) / image.zw;
}

// How much of a pixel lies inside the image of the eye, whose edge fades over one pixel.
float inside_share(vec2 place) {
    vec2 near = min(place, 1.0 - place) / max(fwidth(place), vec2(1.0e-6));
    return clamp(min(near.x, near.y) + 0.5, 0.0, 1.0);
}

void main() {
    vec2 point = display.xy + uv * display.zw;
    float square = dot(point, point);
    vec2 bent = point * (1.0 + square * (lens.x + square * lens.y));
    vec2 red = seen_at(bent, lens.z);
    vec2 green = seen_at(bent, 0.0);
    vec2 blue = seen_at(bent, lens.w);
    vec3 shown = vec3(textureLod(sampler2D(eye_image, eye_sampler), red, 0.0).r * inside_share(red), textureLod(sampler2D(eye_image, eye_sampler), green, 0.0).g * inside_share(green), textureLod(sampler2D(eye_image, eye_sampler), blue, 0.0).b * inside_share(blue));
    frag_color = vec4(shown, 1.0);
}
@end

@program lens3d screen_vs lens3d_fs
