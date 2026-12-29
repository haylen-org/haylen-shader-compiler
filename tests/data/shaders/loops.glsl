// Every way through and out of a loop, which the targets of OpenGL ES take in other statements than the source.
@vs loops_vs
in vec4 position;
out vec2 uv;

void main() {
    uv = position.xy;
    gl_Position = position;
}
@end

@fs loops_fs
layout(binding=0) uniform loops_params {
    vec4 spheres[8];
    int count;
    int steps;
};
in vec2 uv;
out vec4 frag_color;

// A loop that returns from the middle of another one.
int find(vec2 place) {
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            if (column == row) {
                continue;
            }
            if (distance(place, vec2(float(column), float(row))) < 0.5) {
                return row * 4 + column;
            }
        }
    }
    return -1;
}

// Loops whose body is a single statement.
int nearest_sphere(vec3 place) {
    int best = 0;
    for (int index = 1; index < 8; ++index)
        if (spheres[index].w <= 0.0)
            continue;
        else if (distance(place, spheres[index].xyz) < distance(place, spheres[best].xyz))
            best = index;
    for (int index = best; index < 8; ++index)
        if (spheres[index].w > 1.0)
            return index;
    return best;
}

float march(vec3 origin, vec3 direction, out int taken) {
    float travelled = 0.0;
    taken = 0;
    while (taken < steps) {
        ++taken;
        float nearest = 1e9;
        for (int index = 0; index < count; ++index) {
            if (spheres[index].w <= 0.0) {
                continue;
            }
            nearest = min(nearest, distance(origin + direction * travelled, spheres[index].xyz) - spheres[index].w);
        }
        if (nearest < 0.001) {
            break;
        }
        travelled += nearest;
        if (travelled > 100.0) {
            return -1.0;
        }
    }
    return travelled;
}

void main() {
    int taken;
    float travelled = march(vec3(uv, -5.0), vec3(0.0, 0.0, 1.0), taken);
    if (travelled < 0.0) {
        discard;
    }

    int turns = 0;
    do {
        turns += 2;
        if ((turns & 3) == 2) {
            continue;
        }
        switch (turns & 7) {
        case 0:
            travelled *= 0.5;
            break;
        case 4:
            travelled += 1.0;
            break;
        default:
            travelled *= 0.75;
        }
        // Direct3D 11 refuses a "continue" inside a "switch", which leaves the loop around it.
        switch (turns & 3) {
        case 1:
            continue;
        default:
            break;
        }
        travelled += 0.25;
    } while (turns < taken);
    frag_color = vec4(travelled, float(taken), float(find(uv)), float(turns + nearest_sphere(vec3(uv, travelled))));
}
@end

@program loops loops_vs loops_fs
