// Composites the image of a canvas with lighting or post-processing into its destination. The program compiles three times, since a modest GPU reads the textures that a branch guards even where the branch does not run: `composite_lighting_effects` with every step, `composite_lighting` with the light map and the emission alone and `composite` with neither, which a canvas takes when it needs no more.
@feature lighting HAYLEN_COMPOSITE_LIGHTING
@feature effects HAYLEN_COMPOSITE_EFFECTS
@include haylen/screen.glsl
@include haylen/tone.glsl

@fs composite_fs
layout(binding=0) uniform composite_fs_params {
    vec4 tint;
    vec4 fade;
    vec4 grading;
    vec4 vignette;
    // Flags: x enables the light map and the emission, y picks the stage, 0 for everything, 1 for the image before bloom and blur and 2 for the rest, z enables the distortion map, and w keeps the light above 1 of an image that materials read.
    vec4 flags;
    vec4 view;
    vec4 shape;
    vec4 vision_red;
    vec4 vision_green;
    vec4 vision_blue;
    vec4 grain;
    // Tone: x is the curve, 0 for none, 1 for AgX, 2 for ACES, 3 for Reinhard, 4 for Cineon and 5 for the neutral curve, y the exposure, z the white point of Reinhard, and w is 1 for a pass that only maps the tones of an image that already holds every other step and adds the grain and the dither.
    vec4 tone;
};
layout(binding=0) uniform texture2D scene_texture;
layout(binding=1) uniform texture2D light_texture;
layout(binding=2) uniform texture2D emission_texture;
layout(binding=3) uniform texture2D distortion_texture;
layout(binding=4) uniform texture2D bloom_texture;
layout(binding=5) uniform texture2D lut_texture;
layout(binding=0) uniform sampler composite_sampler;

in vec2 uv;
out vec4 frag_color;

// The scene holds colors premultiplied by its coverage, which stays below 1 where a transparent window lets the desktop through, and emitted light also covers what lies behind a transparent window, the way an additive draw does.
vec4 lit_scene(vec2 at) {
    vec4 scene = texture(sampler2D(scene_texture, composite_sampler), at);
#ifdef HAYLEN_COMPOSITE_LIGHTING
    if (flags.x > 0.5) {
        vec3 emission = texture(sampler2D(emission_texture, composite_sampler), at).rgb;
        scene.rgb = scene.rgb * texture(sampler2D(light_texture, composite_sampler), at).rgb + emission;
        scene.a = max(scene.a, max(emission.r, max(emission.g, emission.b)));
    }
#endif
    return scene;
}

// The image before bloom and blur: pixelated into blocks of `shape.x` units, moved down the slope of the blurred coverage of the distortion draws by up to `view.z` units, and split into its colors by `view.w` units toward the corners.
vec4 first_stage() {
    vec2 point = uv;
    if (shape.x > 0.0) {
        vec2 cells = max(view.xy / shape.x, vec2(1.0));
        point = (floor(point * cells) + 0.5) / cells;
    }
#ifdef HAYLEN_COMPOSITE_EFFECTS
    if (flags.z > 0.5) {
        // The slope of the coverage across the deviation `shape.z` of its blur on each side, which spans 0.6827 of the step where a draw goes from nothing to full coverage, so the bend reaches `view.z` units at that edge and fades smoothly around it.
        vec2 reach = max(shape.z, 1.0) / view.xy;
        float right = texture(sampler2D(distortion_texture, composite_sampler), point + vec2(reach.x, 0.0)).a;
        float left = texture(sampler2D(distortion_texture, composite_sampler), point - vec2(reach.x, 0.0)).a;
        float below = texture(sampler2D(distortion_texture, composite_sampler), point + vec2(0.0, reach.y)).a;
        float above = texture(sampler2D(distortion_texture, composite_sampler), point - vec2(0.0, reach.y)).a;
        point -= vec2(right - left, below - above) * view.z / (0.6827 * view.xy);
    }
    if (view.w > 0.0) {
        vec2 shift = (uv - 0.5) * 2.0 * view.w / view.xy;
        vec4 red = lit_scene(point + shift);
        vec4 green = lit_scene(point);
        vec4 blue = lit_scene(point - shift);
        return vec4(red.r, green.g, blue.b, max(green.a, max(red.a, blue.a)));
    }
#endif
    return lit_scene(point);
}

@include_block haylen_srgb
@include_block haylen_encode
@include_block haylen_tone

// Maps the tones of a color premultiplied by its coverage: the color decodes into linear light, takes the exposure and the curve on a display of standard range, and encodes again.
vec3 mapped_tones(vec3 color, float alpha) {
    if (alpha <= 0.0) {
        return color;
    }

    vec3 light = haylen_decode_srgb(max(color / alpha, vec3(0.0))) * tone.y;
    int curve = int(tone.x + 0.5);
    if (curve == 1) {
        light = haylen_agx(light, vec4(1.0), vec4(1.0, 1.0, 1.0, 0.0), 1.0);
    } else if (curve == 2) {
        light = haylen_aces(light, 1.0);
    } else if (curve == 3) {
        light = haylen_reinhard(light, tone.z, 1.0);
    } else if (curve == 4) {
        light = haylen_cineon(light, 1.0);
    } else if (curve == 5) {
        light = haylen_neutral(light, 1.0);
    }
    return haylen_encode_srgb(max(light, vec3(0.0))) * alpha;
}

// Interleaved gradient noise from 0 to 1, which neighboring pixels spread evenly.
float pixel_noise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

// Ends the pass: the tones map where the pass maps them, the grain and the dither follow, and the colors stay within their coverage, unless the image keeps light above 1 for the materials that read it.
vec4 finished(vec3 color, float alpha) {
    if (tone.x > 0.5 || tone.y != 1.0) {
        color = mapped_tones(color, alpha);
    }

    // Grain: x is the strength of the grain, which `grain.z` moves every frame, and y turns on the dither of one step of 8 bits.
    if (grain.x > 0.0) {
        color += (pixel_noise(gl_FragCoord.xy + grain.z * 5.588238) - 0.5) * grain.x * alpha;
    }
    if (grain.y > 0.5) {
        color += (pixel_noise(gl_FragCoord.xy) - 0.5) / 255.0 * alpha;
    }

    if (flags.w > 0.5) {
        return vec4(max(color, vec3(0.0)), alpha);
    }
    return vec4(clamp(color, vec3(0.0), vec3(alpha)), alpha);
}

#ifdef HAYLEN_COMPOSITE_EFFECTS
// Looks the color up in a lookup texture of `shape.y` square cells side by side, one cell for each step of blue, with red across a cell and green down it.
vec3 graded(vec3 color) {
    float cells = shape.y;
    vec3 clamped = clamp(color, vec3(0.0), vec3(1.0));
    float slice = clamped.b * (cells - 1.0);
    float lower = floor(slice);
    float upper = min(lower + 1.0, cells - 1.0);
    vec2 inside = vec2((clamped.r * (cells - 1.0) + 0.5) / (cells * cells), (clamped.g * (cells - 1.0) + 0.5) / cells);
    vec3 first = texture(sampler2D(lut_texture, composite_sampler), inside + vec2(lower / cells, 0.0)).rgb;
    vec3 second = texture(sampler2D(lut_texture, composite_sampler), inside + vec2(upper / cells, 0.0)).rgb;
    return mix(first, second, slice - lower);
}
#endif

void main() {
    if (tone.w > 0.5) {
        vec4 drawn = texture(sampler2D(scene_texture, composite_sampler), uv);
        frag_color = finished(drawn.rgb, drawn.a);
        return;
    }

#ifdef HAYLEN_COMPOSITE_EFFECTS
    vec4 image = flags.y > 1.5 ? texture(sampler2D(scene_texture, composite_sampler), uv) : first_stage();
    if (flags.y > 0.5 && flags.y < 1.5) {
        frag_color = image;
        return;
    }
#else
    vec4 image = first_stage();
#endif
    vec3 color = image.rgb;
    float alpha = image.a;

#ifdef HAYLEN_COMPOSITE_EFFECTS
    // Bloom adds the bright parts of the image, blurred, by `vignette.w`, and covers the pixel as far as it glows.
    if (vignette.w > 0.0) {
        vec3 glow = texture(sampler2D(bloom_texture, composite_sampler), uv).rgb * vignette.w;
        color += glow;
        alpha = max(alpha, min(max(glow.r, max(glow.g, glow.b)), 1.0));
    }
#endif

    // Grading: x is saturation, y is brightness and z is contrast, which pivots on the middle gray of the coverage, and w mixes in the lookup texture.
    float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luminance), color, grading.x);
    color = (color - 0.5 * alpha) * grading.z + 0.5 * alpha;
    color *= grading.y;
    color *= tint.rgb;
#ifdef HAYLEN_COMPOSITE_EFFECTS
    if (grading.w > 0.0 && alpha > 0.0) {
        color = mix(color, graded(color / alpha) * alpha, grading.w);
    }
#endif

    // The rows of the matrix of the color vision option, which shows or corrects a deficiency of color vision.
    color = max(vec3(dot(vision_red.rgb, color), dot(vision_green.rgb, color), dot(vision_blue.rgb, color)), vec3(0.0));

    // Vignette: x is strength, y is inner radius and z is softness.
    float distance_to_center = length(uv - 0.5) * 1.41421356;
    float shade = smoothstep(vignette.y, vignette.y + vignette.z, distance_to_center);
    color *= 1.0 - shade * vignette.x;

    // The fade covers the canvas with an opaque color.
    color = mix(color, fade.rgb, fade.a);
    alpha = min(mix(alpha, 1.0, fade.a), 1.0);

    frag_color = finished(color, alpha);
}
@end


@program composite screen_vs composite_fs
@variants composite [lighting|lighting effects]
