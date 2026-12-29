// The programs that bake the environment of 3D views, each drawing one face of a cube at one mip level through a triangle that covers it: `environment3d_analytic` draws the sky of one color, of a procedural sun over a ground, of a studio or of the debug faces, `environment3d_panorama` resamples a panorama around the whole sphere, `environment3d_cube` resamples a cube, `environment3d_faces` resamples the image of a face that a camera at the middle of the cube sees, `environment3d_filter` filters the sky by the reflection of GGX at the roughness of a mip level, and `environment3d_harmonics` writes the nine spherical harmonics of the light of the sky, one to a pixel. Every sky scales its light by its intensity, and the views turn the cubes by the rotation of the sky as they read them, so a turn bakes nothing.
@include haylen/screen.glsl

@block environment3d_face
// The face that the pass draws, in the order +X, -X, +Y, -Y, +Z and -Z, and the side of the face in pixels.
layout(binding=0) uniform environment3d_face_params {
    vec4 face_settings;
};

const float kPi = 3.14159265358979;

// The direction from the middle of the cube through the middle of the pixel of the face, with the rows of the face from its top.
vec3 face_direction(int face, vec2 pixel, float side) {
    vec2 place = (pixel / side) * 2.0 - 1.0;
    float u = place.x;
    float v = place.y;
    if (face == 0) {
        return normalize(vec3(1.0, -v, -u));
    }
    if (face == 1) {
        return normalize(vec3(-1.0, -v, u));
    }
    if (face == 2) {
        return normalize(vec3(u, 1.0, v));
    }
    if (face == 3) {
        return normalize(vec3(u, -1.0, -v));
    }
    if (face == 4) {
        return normalize(vec3(u, -v, 1.0));
    }
    return normalize(vec3(-u, -v, -1.0));
}
@end

@fs environment3d_analytic_fs
@include_block environment3d_face
// The sky: its kind, 0 for one color, 1 for a procedural sky, 2 for a studio and 3 for the debug faces, and its intensity, the color in linear light, the procedural sky: the direction the light of the sun travels with the cosine of its angular radius, the light of the sun in linear light, and the zenith, horizon and ground colors in linear light, and the six colors of the debug faces in linear light.
layout(binding=2) uniform environment3d_analytic_params {
    vec4 sky_settings;
    vec4 sky_color;
    vec4 sun_direction;
    vec4 sun_light;
    vec4 zenith_color;
    vec4 horizon_color;
    vec4 ground_color;
    vec4 debug_colors[6];
};

out vec4 frag_light;

// The procedural sky blends the zenith into the horizon as the direction rises, the horizon into the ground under it over a narrow band, and adds the disk of the sun with a soft edge and its glow around it.
vec3 procedural_sky(vec3 direction) {
    float height = direction.y;
    vec3 above = mix(horizon_color.rgb, zenith_color.rgb, pow(clamp(height, 0.0, 1.0), 0.45));
    vec3 light = mix(ground_color.rgb, above, smoothstep(-0.04, 0.01, height));
    vec3 toward_sun = -sun_direction.xyz;
    float facing = dot(direction, toward_sun);
    float disk = smoothstep(sun_direction.w - 0.00005, sun_direction.w + 0.00005, facing);
    float glow = pow(max(facing, 0.0), 512.0) * 0.08 + pow(max(facing, 0.0), 16.0) * 0.02;
    float above_ground = smoothstep(-0.02, 0.0, height);
    return light + sun_light.rgb * (disk + glow) * above_ground;
}

// The studio: a soft gray dome, darker toward the floor, with a large softbox above and in front, a strip light on each side and a dim fill behind, so a product shows broad, clean highlights from every side.
float softbox(vec3 direction, vec3 center, vec2 size) {
    vec3 side = normalize(cross(abs(center.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), center));
    vec3 up = cross(center, side);
    float facing = dot(direction, center);
    if (facing <= 0.0) {
        return 0.0;
    }
    vec2 place = vec2(dot(direction, side), dot(direction, up)) / facing;
    vec2 edge = smoothstep(size, size * 0.8, abs(place));
    return edge.x * edge.y;
}

vec3 studio_sky(vec3 direction) {
    float height = direction.y;
    vec3 dome = mix(vec3(0.05), vec3(0.18), smoothstep(-0.3, 0.6, height));
    float light = 0.0;
    light += softbox(direction, normalize(vec3(0.0, 0.85, 0.55)), vec2(0.55, 0.4)) * 6.0;
    light += softbox(direction, normalize(vec3(1.0, 0.25, 0.1)), vec2(0.12, 0.6)) * 3.5;
    light += softbox(direction, normalize(vec3(-1.0, 0.25, 0.1)), vec2(0.12, 0.6)) * 3.5;
    light += softbox(direction, normalize(vec3(0.0, 0.3, -1.0)), vec2(0.6, 0.3)) * 1.2;
    return dome + vec3(light);
}

vec3 debug_sky(vec3 direction) {
    vec3 size = abs(direction);
    if (size.x >= size.y && size.x >= size.z) {
        return direction.x > 0.0 ? debug_colors[0].rgb : debug_colors[1].rgb;
    }
    if (size.y >= size.z) {
        return direction.y > 0.0 ? debug_colors[2].rgb : debug_colors[3].rgb;
    }
    return direction.z > 0.0 ? debug_colors[4].rgb : debug_colors[5].rgb;
}

void main() {
    vec3 direction = face_direction(int(face_settings.x), gl_FragCoord.xy, face_settings.y);
    int kind = int(sky_settings.x + 0.5);
    vec3 light = sky_color.rgb;
    if (kind == 1) {
        light = procedural_sky(direction);
    } else if (kind == 2) {
        light = studio_sky(direction);
    } else if (kind == 3) {
        light = debug_sky(direction);
    }
    frag_light = vec4(light * sky_settings.y, 1.0);
}
@end

@fs environment3d_panorama_fs
@include_block environment3d_face
// The intensity of the sky in its first number, and 1 in its second for a panorama of sRGB values that the sampler does not decode.
layout(binding=2) uniform environment3d_source_params {
    vec4 source_settings;
};
layout(binding=0) uniform texture2D panorama;
layout(binding=0) uniform sampler panorama_sampler;

out vec4 frag_light;

void main() {
    vec3 direction = face_direction(int(face_settings.x), gl_FragCoord.xy, face_settings.y);
    // The panorama runs around the up axis from -z across its width and from straight up to straight down along its height.
    vec2 place = vec2(atan(direction.x, -direction.z) / (2.0 * kPi) + 0.5, acos(clamp(direction.y, -1.0, 1.0)) / kPi);
    vec3 light = textureLod(sampler2D(panorama, panorama_sampler), place, 0.0).rgb;
    if (source_settings.y > 0.5) {
        light = mix(light / 12.92, pow((light + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), light));
    }
    frag_light = vec4(light * source_settings.x, 1.0);
}
@end

@fs environment3d_cube_fs
@include_block environment3d_face
layout(binding=2) uniform environment3d_source_params {
    vec4 source_settings;
};
layout(binding=0) uniform textureCube cube;
layout(binding=0) uniform sampler cube_sampler;

out vec4 frag_light;

void main() {
    vec3 direction = face_direction(int(face_settings.x), gl_FragCoord.xy, face_settings.y);
    vec3 light = textureLod(samplerCube(cube, cube_sampler), direction, 0.0).rgb;
    if (source_settings.y > 0.5) {
        light = mix(light / 12.92, pow((light + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), light));
    }
    frag_light = vec4(light * source_settings.x, 1.0);
}
@end

@fs environment3d_faces_fs
@include_block environment3d_face
layout(binding=2) uniform environment3d_source_params {
    vec4 source_settings;
};
layout(binding=0) uniform texture2D face_image;
layout(binding=0) uniform sampler face_sampler;

out vec4 frag_light;

// The image of the camera that looks along the axis of the face has its right where the face of the cube has its left, since the faces of a cube run the other way around, so the image reads mirrored across its width with its rows from the top as the face.
void main() {
    vec2 place = vec2(1.0 - gl_FragCoord.x / face_settings.y, gl_FragCoord.y / face_settings.y);
    vec3 light = textureLod(sampler2D(face_image, face_sampler), place, 0.0).rgb;
    if (source_settings.y > 0.5) {
        light = mix(light / 12.92, pow((light + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), light));
    }
    frag_light = vec4(light * source_settings.x, 1.0);
}
@end

@fs environment3d_filter_fs
@include_block environment3d_face
// The roughness of the level that the pass writes, the side of the first level of the sky that it reads in pixels and the count of the levels of that sky.
layout(binding=2) uniform environment3d_filter_params {
    vec4 filter_settings;
};
layout(binding=0) uniform textureCube sky;
layout(binding=0) uniform sampler sky_sampler;

out vec4 frag_light;

// The points of the Hammersley set, which spread the samples evenly over the square.
vec2 hammersley(uint index, uint count) {
    uint bits = index;
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return vec2(float(index) / float(count), float(bits) * 2.3283064365386963e-10);
}

// The reflection of GGX of a sky at a roughness around a direction, with the view along the normal, through samples of the half vector that GGX spreads, each read from the mip level whose texels cover the solid angle that the sample stands for, so few samples blur without noise.
void main() {
    vec3 normal = face_direction(int(face_settings.x), gl_FragCoord.xy, face_settings.y);
    float roughness = filter_settings.x;
    if (roughness <= 0.0) {
        frag_light = vec4(textureLod(samplerCube(sky, sky_sampler), normal, 0.0).rgb, 1.0);
        return;
    }

    vec3 side = normalize(cross(abs(normal.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), normal));
    vec3 up = cross(normal, side);
    float alpha = roughness * roughness;
    float texel_angle = 4.0 * kPi / (6.0 * filter_settings.y * filter_settings.y);
    const uint kSamples = 64u;
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (uint index = 0u; index < kSamples; ++index) {
        vec2 point = hammersley(index, kSamples);
        float cos_theta = sqrt((1.0 - point.y) / (1.0 + (alpha * alpha - 1.0) * point.y));
        float sin_theta = sqrt(1.0 - cos_theta * cos_theta);
        float phi = 2.0 * kPi * point.x;
        vec3 half_vector = normalize(side * (sin_theta * cos(phi)) + up * (sin_theta * sin(phi)) + normal * cos_theta);
        vec3 light_direction = 2.0 * dot(normal, half_vector) * half_vector - normal;
        float n_dot_l = dot(normal, light_direction);
        if (n_dot_l <= 0.0) {
            continue;
        }

        float a2 = alpha * alpha;
        float d = cos_theta * cos_theta * (a2 - 1.0) + 1.0;
        float distribution = a2 / (kPi * d * d);
        float pdf = distribution * 0.25;
        float sample_angle = 1.0 / (float(kSamples) * pdf + 1e-4);
        float level = clamp(0.5 * log2(sample_angle / texel_angle) + 1.0, 0.0, filter_settings.z - 1.0);
        sum += textureLod(samplerCube(sky, sky_sampler), light_direction, level).rgb * n_dot_l;
        total += n_dot_l;
    }
    frag_light = vec4(sum / max(total, 1e-4), 1.0);
}
@end

@fs environment3d_harmonics_fs
// The side in pixels of the faces of the level of the sky that the integral reads and that level.
layout(binding=2) uniform environment3d_harmonics_params {
    vec4 harmonics_settings;
};
layout(binding=0) uniform textureCube sky;
layout(binding=0) uniform sampler sky_sampler;

out vec4 frag_harmonic;

const float kPi = 3.14159265358979;

vec3 cube_direction(int face, vec2 place) {
    float u = place.x;
    float v = place.y;
    if (face == 0) {
        return vec3(1.0, -v, -u);
    }
    if (face == 1) {
        return vec3(-1.0, -v, u);
    }
    if (face == 2) {
        return vec3(u, 1.0, v);
    }
    if (face == 3) {
        return vec3(u, -1.0, -v);
    }
    if (face == 4) {
        return vec3(u, -v, 1.0);
    }
    return vec3(-u, -v, -1.0);
}

// The real spherical harmonic of the band and the order of the pixel, from 0 to 8.
float harmonic(int index, vec3 d) {
    if (index == 0) {
        return 0.282095;
    }
    if (index == 1) {
        return 0.488603 * d.y;
    }
    if (index == 2) {
        return 0.488603 * d.z;
    }
    if (index == 3) {
        return 0.488603 * d.x;
    }
    if (index == 4) {
        return 1.092548 * d.x * d.y;
    }
    if (index == 5) {
        return 1.092548 * d.y * d.z;
    }
    if (index == 6) {
        return 0.315392 * (3.0 * d.z * d.z - 1.0);
    }
    if (index == 7) {
        return 1.092548 * d.x * d.z;
    }
    return 0.546274 * (d.x * d.x - d.y * d.y);
}

// The projection of the light of the sky on one spherical harmonic, each texel of the faces weighed by the solid angle that it covers.
void main() {
    int index = int(gl_FragCoord.x);
    int side = int(harmonics_settings.x);
    vec3 sum = vec3(0.0);
    for (int face = 0; face < 6; ++face) {
        for (int row = 0; row < side; ++row) {
            for (int column = 0; column < side; ++column) {
                vec2 place = (vec2(float(column), float(row)) + 0.5) / float(side) * 2.0 - 1.0;
                vec3 direction = cube_direction(face, place);
                float length_squared = dot(direction, direction);
                float solid_angle = 4.0 / (float(side * side) * length_squared * sqrt(length_squared));
                vec3 unit = direction * inversesqrt(length_squared);
                sum += textureLod(samplerCube(sky, sky_sampler), unit, harmonics_settings.y).rgb * harmonic(index, unit) * solid_angle;
            }
        }
    }
    frag_harmonic = vec4(sum, 1.0);
}
@end

@program environment3d_analytic screen_vs environment3d_analytic_fs
@program environment3d_panorama screen_vs environment3d_panorama_fs
@program environment3d_cube screen_vs environment3d_cube_fs
@program environment3d_faces screen_vs environment3d_faces_fs
@program environment3d_filter screen_vs environment3d_filter_fs
@program environment3d_harmonics screen_vs environment3d_harmonics_fs
