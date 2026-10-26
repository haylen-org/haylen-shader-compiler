// The programs that draw the clouds of gaussian splats of `graphics3d::Splats3D` in a view. The program `splat3d` draws each splat that the order of the cloud names as the ellipse that its gaussian covers on the screen out to three standard deviations, in the color of its spherical harmonics toward the eye and in the color space of the cloud, premultiplied by its alpha, into the layer of the clouds of the view, where the splats blend from the farthest to the nearest as `KHR_gaussian_splatting` asks, before any change of color space. Its variant `coverage` draws the alpha alone, which the reactive mask of a view keeps, and its variant `seen` the alpha with the share of it that no surface of the G-buffer hides, which the masks of the effects of the post chain keep. The program `splatlay3d` lays the layer over the view as light: it takes the color back from its alpha, decodes it into linear light and covers what lies behind it, and its variant `additive` covers the light that the blended surfaces of a view whose camera clears only its depth add by the same share. The variants `stereo` draw both eyes of a view of two eyes at once.
@include haylen/3d/stereo3d.glsl
@include haylen/3d/view3d.glsl
@include haylen/tone.glsl

@feature logdepth HAYLEN_LOG_DEPTH
@feature coverage HAYLEN_COVERAGE
@feature seen HAYLEN_SEEN
@feature additive HAYLEN_ADDITIVE

@vs splat3d_vs
@requires multiview feature=stereo
@include_block haylen_view3d

// The matrices from the space of the cloud to the clip space of each eye and the eyes in that space, the turn of the directions of the cloud into the space of its harmonics, the tint of the instance in the color space of the cloud, the size of the view in pixels with the degree of the harmonics and the texels that the higher harmonics of a splat take, and the numbers of logarithmic depth.
layout(binding=0) uniform splat3d_draw {
    mat4 splat_clip[2];
    vec4 splat_eye[2];
    mat4 splat_turn;
    vec4 splat_tint;
    vec4 splat_view;
    vec4 splat_log_depth;
};

// The center of each splat with the radius of its cutoff, three texels with its rotation, its scale with the reach of its higher harmonics and the color of its first harmonic with its opacity, the higher harmonics as bytes from the reach below 0 to the reach above it, and the splat that each place of the order draws, below 0 for none.
@sample_type splat_centers unfilterable_float
@sampler_type splat_centers_sampler nonfiltering
layout(binding=0) uniform texture2D splat_centers;
layout(binding=0) uniform sampler splat_centers_sampler;
@sampler_type splat_shapes_sampler nonfiltering
layout(binding=1) uniform texture2DArray splat_shapes;
layout(binding=1) uniform sampler splat_shapes_sampler;
@sampler_type splat_harmonics_sampler nonfiltering
layout(binding=2) uniform texture2DArray splat_harmonics;
layout(binding=2) uniform sampler splat_harmonics_sampler;
@sample_type splat_order unfilterable_float
@sampler_type splat_order_sampler nonfiltering
layout(binding=3) uniform texture2D splat_order;
layout(binding=3) uniform sampler splat_order_sampler;

out vec2 splat_offset;
flat out vec4 splat_color;
#ifdef HAYLEN_LOG_DEPTH
flat out float splat_depth;
#endif
#ifdef HAYLEN_SEEN
flat out float splat_distance;
#endif
#if defined(HAYLEN_STEREO) && defined(HAYLEN_SEEN)
flat out int haylen_view_eye;
#endif

// The images hold 2048 texels in a row, and those of several texels for each splat 2048 rows in a layer.
ivec2 splat_texel(int index) {
    return ivec2(index & 2047, index >> 11);
}

ivec3 splat_layer_texel(int index) {
    return ivec3(index & 2047, (index >> 11) & 2047, index >> 22);
}

vec4 splat_shape(int splat, int part) {
    return texelFetch(sampler2DArray(splat_shapes, splat_shapes_sampler), splat_layer_texel(splat * 3 + part), 0);
}

// The channels of the higher harmonics lie one after another, the red, green and blue of a coefficient and then those of the next.
void splat_read_harmonics(int splat, int texels, float reach, out float values[72]) {
    int first = splat * texels;
    for (int texel = 0; texel < texels; ++texel) {
        vec4 bytes = (texelFetch(sampler2DArray(splat_harmonics, splat_harmonics_sampler), splat_layer_texel(first + texel), 0) * 255.0 - 128.0) / 127.0 * reach;
        values[texel * 4] = bytes.x;
        values[texel * 4 + 1] = bytes.y;
        values[texel * 4 + 2] = bytes.z;
        values[texel * 4 + 3] = bytes.w;
    }
}

// The light that the higher harmonics of the splat up to its degree add toward a direction in their space, in the order of the coefficients of `KHR_gaussian_splatting`.
vec3 splat_higher_harmonics(int splat, int degree, int texels, float reach, vec3 d) {
    float values[72];
    splat_read_harmonics(splat, texels, reach, values);
    float basis[24];
    basis[0] = -0.4886025119029199 * d.y;
    basis[1] = 0.4886025119029199 * d.z;
    basis[2] = -0.4886025119029199 * d.x;
    int count = 3;
    float xx = d.x * d.x;
    float yy = d.y * d.y;
    float zz = d.z * d.z;
    if (degree > 1) {
        basis[3] = 1.0925484305920792 * d.x * d.y;
        basis[4] = -1.0925484305920792 * d.y * d.z;
        basis[5] = 0.31539156525252005 * (2.0 * zz - xx - yy);
        basis[6] = -1.0925484305920792 * d.x * d.z;
        basis[7] = 0.5462742152960396 * (xx - yy);
        count = 8;
    }

    if (degree > 2) {
        basis[8] = -0.5900435899266435 * d.y * (3.0 * xx - yy);
        basis[9] = 2.890611442640554 * d.x * d.y * d.z;
        basis[10] = -0.4570457994644658 * d.y * (4.0 * zz - xx - yy);
        basis[11] = 0.3731763325901154 * d.z * (2.0 * zz - 3.0 * xx - 3.0 * yy);
        basis[12] = -0.4570457994644658 * d.x * (4.0 * zz - xx - yy);
        basis[13] = 1.445305721320277 * d.z * (xx - yy);
        basis[14] = -0.5900435899266435 * d.x * (xx - 3.0 * yy);
        count = 15;
    }

    if (degree > 3) {
        basis[15] = 2.5033429417967046 * d.x * d.y * (xx - yy);
        basis[16] = -1.7701307697799304 * d.y * d.z * (3.0 * xx - yy);
        basis[17] = 0.9461746957575601 * d.x * d.y * (7.0 * zz - 1.0);
        basis[18] = -0.6690465435572892 * d.y * d.z * (7.0 * zz - 3.0);
        basis[19] = 0.10578554691520431 * ((35.0 * zz - 30.0) * zz + 3.0);
        basis[20] = -0.6690465435572892 * d.x * d.z * (7.0 * zz - 3.0);
        basis[21] = 0.47308734787878004 * (xx - yy) * (7.0 * zz - 1.0);
        basis[22] = -1.7701307697799304 * d.x * d.z * (xx - 3.0 * yy);
        basis[23] = 0.6258357354491761 * (xx * (xx - 3.0 * yy) - yy * (3.0 * xx - yy));
        count = 24;
    }

    vec3 light = vec3(0.0);
    for (int index = 0; index < count; ++index) {
        light += basis[index] * vec3(values[index * 3], values[index * 3 + 1], values[index * 3 + 2]);
    }

    return light;
}

// Places a vertex that draws nothing outside the view.
void splat_hide() {
    splat_offset = vec2(0.0);
    splat_color = vec4(0.0);
#ifdef HAYLEN_LOG_DEPTH
    splat_depth = 0.0;
#endif
#ifdef HAYLEN_SEEN
    splat_distance = 1.0;
#endif
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
}

void main() {
#ifdef HAYLEN_STEREO
    int eye = int(gl_ViewIndex);
#else
    int eye = 0;
#endif
#if defined(HAYLEN_STEREO) && defined(HAYLEN_SEEN)
    haylen_view_eye = eye;
#endif

    // Each instance of the shared indices draws the quads of 128 places of the order.
    int place = gl_InstanceIndex * 128 + gl_VertexIndex / 4;
    int corner = gl_VertexIndex % 4;
    ivec2 place_texel = splat_texel(place);
    if (place_texel.y >= textureSize(sampler2D(splat_order, splat_order_sampler), 0).y) {
        splat_hide();
        return;
    }

    float ordered = texelFetch(sampler2D(splat_order, splat_order_sampler), place_texel, 0).r;
    if (ordered < 0.0) {
        splat_hide();
        return;
    }

    int splat = int(ordered);
    vec3 center = texelFetch(sampler2D(splat_centers, splat_centers_sampler), splat_texel(splat), 0).xyz;
    vec4 rotation = splat_shape(splat, 0);
    vec4 scale = splat_shape(splat, 1);
    vec4 base = splat_shape(splat, 2);
    mat4 projection = splat_clip[eye];
    vec4 clip = projection * vec4(center, 1.0);
    if (clip.w <= 0.0 || base.a <= 0.0) {
        splat_hide();
        return;
    }

    // The derivatives of the place on the screen in pixels along the axes of the cloud, turned and stretched into the axes of the ellipsoid, give the covariance of the gaussian on the screen, which a filter of a third of a pixel keeps from drawing thinner than a pixel.
    vec2 half_size = splat_view.xy * 0.5;
    vec3 row_x = vec3(projection[0][0], projection[1][0], projection[2][0]);
    vec3 row_y = vec3(projection[0][1], projection[1][1], projection[2][1]);
    vec3 row_w = vec3(projection[0][3], projection[1][3], projection[2][3]);
    float w = clip.w;
    vec3 along_x = half_size.x * (row_x - clip.x / w * row_w) / w;
    vec3 along_y = half_size.y * (row_y - clip.y / w * row_w) / w;
    vec4 inverse_rotation = vec4(-rotation.xyz, rotation.w);
    vec3 spread_x = scale.xyz * (along_x + 2.0 * cross(inverse_rotation.xyz, cross(inverse_rotation.xyz, along_x) + inverse_rotation.w * along_x));
    vec3 spread_y = scale.xyz * (along_y + 2.0 * cross(inverse_rotation.xyz, cross(inverse_rotation.xyz, along_y) + inverse_rotation.w * along_y));
    float a = dot(spread_x, spread_x) + 0.3;
    float b = dot(spread_x, spread_y);
    float c = dot(spread_y, spread_y) + 0.3;

    // The axes of the ellipse on the screen, from the eigenvectors of the covariance, whose eigenvalues are the squares of its standard deviations.
    float middle = 0.5 * (a + c);
    float radius = length(vec2(0.5 * (a - c), b));
    float major = middle + radius;
    float minor = max(middle - radius, 0.0);
    vec2 major_axis = a >= c ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    vec2 leaning = a >= c ? vec2(major - c, b) : vec2(b, major - a);
    if (dot(leaning, leaning) > 0.0) {
        major_axis = normalize(leaning);
    }

    vec2 minor_axis = vec2(-major_axis.y, major_axis.x);
    splat_offset = vec2(corner == 1 || corner == 2 ? 3.0 : -3.0, corner > 1 ? 3.0 : -3.0);
    vec2 pixels = splat_offset.x * sqrt(major) * major_axis + splat_offset.y * sqrt(minor) * minor_axis;

    // The harmonics take the direction from the eye to the splat in their space, so a cloud that its instance turns keeps its colors on its splats. A color below 0 clamps to 0.
    vec3 color = base.rgb;
    int degree = int(splat_view.z);
    if (degree > 0) {
        vec3 direction = normalize(mat3(splat_turn) * (center - splat_eye[eye].xyz));
        color += splat_higher_harmonics(splat, degree, int(splat_view.w), scale.w, direction);
    }

    splat_color = vec4(max(color, vec3(0.0)), base.a) * splat_tint;
    gl_Position = clip + vec4(pixels / half_size * w, 0.0, 0.0);
#ifdef HAYLEN_LOG_DEPTH
    splat_depth = haylen_log_depth(w, splat_log_depth);
#endif
#ifdef HAYLEN_SEEN
    splat_distance = w;
#endif
}
@end

@fs splat3d_fs
#ifdef HAYLEN_SEEN
@include_block haylen_stereo3d

// The numbers that turn a depth of the G-buffer into the reciprocal of its distance along the camera, those of logarithmic depth, and the share of that distance that a splat may lie behind a surface and still count as in sight, with 1 for a view of logarithmic depth.
layout(binding=1) uniform splat3d_seen {
    vec4 splat_depth_numbers;
    vec4 splat_scene_logarithm;
    vec4 splat_sight;
};

@sample_type splat_scene depth
@sampler_type splat_scene_sampler nonfiltering
layout(binding=4) uniform haylen_layer_texture splat_scene;
layout(binding=4) uniform sampler splat_scene_sampler;

float splat_scene_inverse_distance(float depth) {
    if (splat_sight.y > 0.5) {
        float spread = splat_scene_logarithm.z > 0.5 ? 1.0 - depth : depth;
        return splat_scene_logarithm.x * exp2(-spread / splat_scene_logarithm.y);
    }

    return (splat_depth_numbers.z * depth + splat_depth_numbers.w) / (splat_depth_numbers.x * depth + splat_depth_numbers.y);
}
#endif

in vec2 splat_offset;
flat in vec4 splat_color;
#ifdef HAYLEN_LOG_DEPTH
flat in float splat_depth;
#endif
#ifdef HAYLEN_SEEN
flat in float splat_distance;
#endif

layout(location=0) out vec4 frag_color;

void main() {
#ifdef HAYLEN_LOG_DEPTH
    gl_FragDepth = splat_depth;
#endif
    float spread = dot(splat_offset, splat_offset);
    float alpha = splat_color.a * exp(-0.5 * spread);
    if (spread > 9.0 || alpha < 1.0 / 512.0) {
        discard;
    }

#if defined(HAYLEN_COVERAGE)
    frag_color = vec4(alpha);
#elif defined(HAYLEN_SEEN)
    float scene = splat_scene_inverse_distance(texelFetch(haylen_layer_sampler(splat_scene, splat_scene_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0).r);
    float seen = scene * (1.0 - splat_sight.x) * splat_distance <= 1.0 ? alpha : 0.0;
    frag_color = vec4(alpha, seen, 0.0, alpha);
#else
    frag_color = vec4(splat_color.rgb * alpha, alpha);
#endif
}
@end

@fs splatlay3d_fs
@include_block haylen_stereo3d
@include_block haylen_srgb

// 1 for a layer in the colors of display sRGB and 0 for one in linear light, and 1 for a view of 8 bits, which keeps its light compressed as x / (1 + x) on each channel.
layout(binding=0) uniform splatlay3d_settings {
    vec4 splat_lay;
};

@sampler_type splat_layer_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture splat_layer;
layout(binding=0) uniform sampler splat_layer_sampler;

layout(location=0) out vec4 frag_color;
#ifdef HAYLEN_ADDITIVE
layout(location=1) out vec4 frag_additive;
#endif

void main() {
    vec4 layer = texelFetch(haylen_layer_sampler(splat_layer, splat_layer_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0);
    if (layer.a <= 0.0) {
        discard;
    }

    vec3 light = layer.rgb / layer.a;
    if (splat_lay.x > 0.5) {
        light = haylen_decode_srgb(light);
    }

    if (splat_lay.y > 0.5) {
        light = light / (1.0 + light);
    }

    frag_color = vec4(light * layer.a, layer.a);
#ifdef HAYLEN_ADDITIVE
    frag_additive = vec4(0.0, 0.0, 0.0, layer.a);
#endif
}
@end

@program splat3d splat3d_vs splat3d_fs
@program splatlay3d stereo3d_vs splatlay3d_fs

@variants splat3d [logdepth] [stereo]
@variants splat3d (coverage) [logdepth] [stereo]
@variants splat3d (seen) [stereo]
@variants splatlay3d [additive] [stereo]
