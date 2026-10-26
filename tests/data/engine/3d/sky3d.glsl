// The sky queue of a 3D view, which draws behind its surfaces at the farthest depth, so only the pixels that no surface covers take it. The program `sky3d_image` shows the background image of the camera as light, fitted to the view, over the clear color.
@include haylen/tone3d.glsl

@vs sky3d_vs
layout(binding=1) uniform sky3d_vs_params {
    // The farthest depth of the graphics API in its first number.
    vec4 far_depth;
};

void main() {
    // A single triangle covers the view at the farthest depth.
    vec2 corner = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    gl_Position = vec4(corner * 2.0 - 1.0, far_depth.x, 1.0);
}
@end

@fs sky3d_image_fs
// The scale and offset that take a point of the view, from 0 at the top-left to 1 at the bottom-right, to the texture coordinates of the image. The settings: the factor of the light, which holds the intensity and the exposure, 1 for a view of 8 bits, which keeps its light compressed, 1 for an image that the fit contains, whose texture coordinates outside the image show nothing, and 1 for an image of sRGB values that the sampler does not decode. The pixels: the size of the view, 1 when its rows run from the bottom and 1 for a view whose format holds no light below 0.
layout(binding=0) uniform sky3d_image_params {
    vec4 fit;
    vec4 settings;
    vec4 pixels;
};
layout(binding=0) uniform texture2D background_image;
layout(binding=0) uniform sampler background_sampler;

out vec4 frag_color;

@include_block haylen_gamut3d
@include_block haylen_srgb3d

void main() {
    vec2 point = gl_FragCoord.xy / pixels.xy;
    if (pixels.z > 0.5) {
        point.y = 1.0 - point.y;
    }

    // The image is read before the bars of a contained image discard their pixels, so its lookup keeps the slopes of its texture coordinates in every pixel.
    vec2 uv = point * fit.xy + fit.zw;
    vec4 texel = texture(sampler2D(background_image, background_sampler), uv);
    if (settings.z > 0.5 && (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))))) {
        discard;
    }

    vec3 light = settings.w > 0.5 ? haylen_decode_srgb(texel.rgb) : texel.rgb;
    light *= settings.x;
    if (pixels.w > 0.5) {
        light = haylen_fit_gamut(light, vec3(0.2126, 0.7152, 0.0722));
    }
    if (settings.y > 0.5) {
        light = light / (1.0 + light);
    }

    // The image draws premultiplied by its alpha over the clear color.
    frag_color = vec4(light * texel.a, texel.a);
}
@end

@program sky3d_image sky3d_vs sky3d_image_fs
