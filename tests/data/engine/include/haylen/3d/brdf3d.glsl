// The terms of the reflection of light that the lit surfaces of 3D are made of, which a program pastes into its fragment stage with `@include_block haylen_brdf3d` and every surface shader has through `haylen/3d/lighting3d.glsl`: the distribution of microfacets of GGX, the visibility of Smith correlated by height, the Fresnel reflectance of Schlick, the diffuse light of Lambert and of Burley, and the light that rough surfaces give back for the bounces between their microfacets. They read no texture and no buffer, so a program of an app that lights by a model of its own takes them as they are.
@block haylen_brdf3d
const float kHaylenPi = 3.14159265;

// The distribution of microfacets of GGX at the cosine between the normal and the half vector, for a width of the highlight that is the roughness squared.
float haylen_distribution_ggx(float n_dot_h, float alpha) {
    float alpha2 = alpha * alpha;
    float spread = n_dot_h * n_dot_h * (alpha2 - 1.0) + 1.0;
    return alpha2 / (kHaylenPi * spread * spread);
}

// The visibility term of Smith, correlated by height, which holds the denominator of the specular reflection.
float haylen_visibility_smith(float n_dot_l, float n_dot_v, float alpha) {
    float alpha2 = alpha * alpha;
    float view_term = n_dot_l * sqrt(n_dot_v * n_dot_v * (1.0 - alpha2) + alpha2);
    float light_term = n_dot_v * sqrt(n_dot_l * n_dot_l * (1.0 - alpha2) + alpha2);
    return 0.5 / (view_term + light_term);
}

// The reflectance of Schlick at a cosine between the view and the half vector, from the reflectance at a head-on view to the one at a grazing view.
vec3 haylen_fresnel_schlick(vec3 f0, vec3 f90, float cosine) {
    float grazing = 1.0 - clamp(cosine, 0.0, 1.0);
    float grazing2 = grazing * grazing;
    return f0 + (f90 - f0) * (grazing2 * grazing2 * grazing);
}

// The diffuse light of Lambert for each unit of the diffuse color, the same toward every view.
float haylen_diffuse_lambert() {
    return 1.0 / kHaylenPi;
}

// The diffuse light of Burley for each unit of the diffuse color, which darkens a smooth surface and brightens a rough one at grazing angles, from the cosines of the light and the view with the normal, the cosine between the light and the half vector and the roughness.
float haylen_diffuse_burley(float n_dot_l, float n_dot_v, float l_dot_h, float roughness) {
    float grazing = 0.5 + 2.0 * roughness * l_dot_h * l_dot_h;
    float light_scatter = 1.0 + (grazing - 1.0) * pow(1.0 - clamp(n_dot_l, 0.0, 1.0), 5.0);
    float view_scatter = 1.0 + (grazing - 1.0) * pow(1.0 - clamp(n_dot_v, 0.0, 1.0), 5.0);
    return light_scatter * view_scatter / kHaylenPi;
}

// The scale of the specular reflection that gives back the light a rough surface loses between its microfacets, from the reflectance at a head-on view and the scale and bias of the reflection of a sky of one radiance, whose sum is the share that a white surface keeps after one bounce.
vec3 haylen_multiple_scattering(vec3 f0, vec2 sky_share) {
    return 1.0 + f0 * (1.0 / max(sky_share.x + sky_share.y, 1e-4) - 1.0);
}
@end
