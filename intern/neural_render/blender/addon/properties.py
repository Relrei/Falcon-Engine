# SPDX-FileCopyrightText: 2011-2022 Blender Foundation
#
# SPDX-License-Identifier: Apache-2.0
# Modified for Falcon Engine by Relrei, 2026.

from __future__ import annotations

import bpy
import math
from bpy.props import (
    BoolProperty,
    CollectionProperty,
    FloatVectorProperty,
    EnumProperty,
    FloatProperty,
    IntProperty,
    PointerProperty,
    StringProperty,
)
from bpy.app.translations import (
    contexts as i18n_contexts,
    pgettext_n as n_,
    pgettext_rpt as rpt_,
)

from math import pi

import warnings

# enums

from . import engine
from . import camera

enum_devices = (
    ('CPU', "CPU", "Use CPU for rendering"),
    ('GPU', "GPU Compute",
        "Use GPU compute device only for rendering, configured in the system tab in the user preferences"),
    ('GPU_CPU', "GPU + CPU",
        "Use both GPU and CPU devices for rendering"),
)

enum_bvh_layouts = (
    ('BVH2', "BVH2", "", 1),
    ('EMBREE', "Embree", "", 4),
)

enum_bvh_types = (
    ('DYNAMIC_BVH', "Dynamic BVH", "Objects can be individually updated, at the cost of slower render time"),
    ('STATIC_BVH', "Static BVH", "Any object modification requires a complete BVH rebuild, but renders faster"),
)

enum_filter_types = (
    ('BOX', "Box", "Box filter"),
    ('GAUSSIAN', "Gaussian", "Gaussian filter"),
    ('BLACKMAN_HARRIS', "Blackman-Harris", "Blackman-Harris filter"),
)

enum_curve_shape = (
    ('RIBBONS',
     "Rounded Ribbons",
     "Render curves as flat ribbons with rounded normals, for fast rendering"),
    ('THICK',
     "3D Curves",
     "Render curves as circular 3D geometry, for accurate results when viewing closely"),
    ('THICK_LINEAR',
     "Linear 3D Curves",
     "Render curves as circular 3D geometry, with linear interpolation between control points, for fast rendering"),
)

enum_use_layer_samples = (
    ('USE', "Use", "Per render layer number of samples override scene samples"),
    ('BOUNDED', "Bounded", "Bound per render layer number of samples by global samples"),
    ('IGNORE', "Ignore", "Ignore per render layer number of samples"),
)


def enum_sampling_pattern(self, context):
    prefs = context.preferences
    use_debug = prefs.experimental.use_cycles_debug and prefs.view.show_developer_ui

    items = [
        ('AUTOMATIC',
         n_("Automatic"),
         n_("Use a blue-noise sampling pattern, which optimizes the frequency distribution of noise, for random sampling. For viewport rendering, optimize first sample quality for interactive preview"),
         5)]

    debug_items = [
        ('SOBOL_BURLEY',
         n_("Sobol-Burley"),
         n_("Use on-the-fly computed Owen-scrambled Sobol for random sampling"),
         0),
        ('TABULATED_SOBOL',
         n_("Tabulated Sobol"),
         n_("Use pre-computed tables of Owen-scrambled Sobol for random sampling"),
         1),
        ('BLUE_NOISE',
         n_("Blue-Noise (pure)"),
         n_("Use a blue-noise pattern, which optimizes the frequency distribution of noise, for random sampling"),
         2),
        ('BLUE_NOISE_FIRST',
         n_("Blue-Noise (first)"),
         n_("Use a blue-noise pattern for the first sample, then use Tabulated Sobol for the remaining samples, for random sampling"),
         3),
        ('BLUE_NOISE_ROUND',
         n_("Blue-Noise (round)"),
         n_("Use a blue-noise sequence with a length rounded up to the next power of 2, for random sampling"),
         4),
    ]

    non_debug_items = [
        ('TABULATED_SOBOL',
         n_("Classic"),
         n_("Use pre-computed tables of Owen-scrambled Sobol for random sampling"),
         1),
        ('BLUE_NOISE',
         n_("Blue-Noise"),
         n_("Use a blue-noise pattern, which optimizes the frequency distribution of noise, for random sampling"),
         2),
    ]

    if use_debug:
        return items + debug_items
    else:
        return items + non_debug_items


enum_emission_sampling = (
    ('NONE',
     'None',
     "Do not use this surface as a light for sampling",
     0),
    ('AUTO',
     'Auto',
     "Automatically determine if the surface should be treated as a light for sampling, based on estimated emission intensity",
     1),
    ('FRONT',
     'Front',
     "Treat only front side of the surface as a light, usually for closed meshes whose interior is not visible",
     2),
    ('BACK',
     'Back',
     "Treat only back side of the surface as a light for sampling",
     3),
    ('FRONT_BACK',
     'Front and Back',
     "Treat surface as a light for sampling, emitting from both the front and back side",
     4),
)

enum_volume_sampling = (
    ('DISTANCE',
     "Distance",
     "Use distance sampling, best for dense volumes with lights far away"),
    ('EQUIANGULAR',
     "Equiangular",
     "Use equiangular sampling, best for volumes with low density with light inside or near the volume"),
    ('MULTIPLE_IMPORTANCE',
     "Multiple Importance",
     "Combine distance and equiangular sampling for volumes where neither method is ideal"),
)

enum_volume_interpolation = (
    ('LINEAR', "Linear", "Good smoothness and speed"),
    ('CUBIC', "Cubic", "Smoothed high quality interpolation, but slower")
)

enum_world_mis = (
    ('NONE',
     "None",
     "Do not sample the background, faster but might cause noise for non-solid backgrounds"),
    ('AUTOMATIC',
     "Auto",
     "Automatically try to determine the best setting"),
    ('MANUAL',
     "Manual",
     "Manually set the resolution of the sampling map, higher values are slower and require more memory but reduce noise"))

enum_device_type = (
    ('CPU', "CPU", "CPU", 0),
    ('CUDA', "CUDA", "CUDA", 1),
    ('OPTIX', "OptiX", "OptiX", 3),
    ('HIP', "HIP", "HIP", 4),
    ('METAL', "Metal", "Metal", 5),
    ('ONEAPI', "oneAPI", "oneAPI", 6)
)

enum_texture_limit = (
    ('OFF', "No Limit", "No texture size limit", 0),
    ('128', "128", "Limit texture size to 128 pixels", 1),
    ('256', "256", "Limit texture size to 256 pixels", 2),
    ('512', "512", "Limit texture size to 512 pixels", 3),
    ('1024', "1024", "Limit texture size to 1024 pixels", 4),
    ('2048', "2048", "Limit texture size to 2048 pixels", 5),
    ('4096', "4096", "Limit texture size to 4096 pixels", 6),
    ('8192', "8192", "Limit texture size to 8192 pixels", 7),
)


enum_fast_gi_method = (
    ('REPLACE', "Replace", "Replace global illumination with ambient occlusion after a specified number of bounces"),
    ('ADD', "Add", "Add ambient occlusion to diffuse surfaces"),
)

# NOTE: Identifiers are expected to be an upper case version of identifiers from  `Pass::get_type_enum()`
enum_view3d_shading_render_pass = (
    ('', "General", ""),

    ('COMBINED', "Combined", "Show the Combined Render pass"),
    ('EMISSION', "Emission", "Show the Emission render pass"),
    ('BACKGROUND', "Background", "Show the Background render pass"),
    ('AO', "Ambient Occlusion", "Show the Ambient Occlusion render pass"),
    ('SHADOW_CATCHER', "Shadow Catcher", "Show the Shadow Catcher render pass"),

    ('', "Light", ""),

    ('DIFFUSE_DIRECT', "Diffuse Direct", "Show the Diffuse Direct render pass"),
    ('DIFFUSE_INDIRECT', "Diffuse Indirect", "Show the Diffuse Indirect render pass"),
    ('DIFFUSE_COLOR', "Diffuse Color", "Show the Diffuse Color render pass"),

    ('GLOSSY_DIRECT', "Glossy Direct", "Show the Glossy Direct render pass"),
    ('GLOSSY_INDIRECT', "Glossy Indirect", "Show the Glossy Indirect render pass"),
    ('GLOSSY_COLOR', "Glossy Color", "Show the Glossy Color render pass"),

    ('', "", ""),

    ('TRANSMISSION_DIRECT', "Transmission Direct", "Show the Transmission Direct render pass"),
    ('TRANSMISSION_INDIRECT', "Transmission Indirect", "Show the Transmission Indirect render pass"),
    ('TRANSMISSION_COLOR', "Transmission Color", "Show the Transmission Color render pass"),

    ('VOLUME_DIRECT', "Volume Direct", "Show the Volume Direct render pass"),
    ('VOLUME_INDIRECT', "Volume Indirect", "Show the Volume Indirect render pass"),

    ('', "Data", ""),

    ('POSITION', "Position", "Show the Position render pass"),
    ('NORMAL', "Normal", "Show the Normal render pass"),
    ('UV', "UV", "Show the UV render pass"),
    ('MIST', "Mist", "Show the Mist render pass"),
    ('DENOISING_ALBEDO', "Denoising Albedo", "Albedo pass used by denoiser"),
    ('DENOISING_SPECULAR_ALBEDO', "Denoising Specular Albedo", "Specular albedo pass used by denoiser"),
    ('DENOISING_NORMAL', "Denoising Normal", "Normal pass used by denoiser"),
    ('DENOISING_ROUGHNESS', "Denoising Roughness", "Roughness pass used by denoiser"),
    ('DENOISING_DEPTH', "Denoising Depth", "Depth pass used by denoiser"),
    ('DENOISING_BACKWARD_MOTION', "Denoising Backward Motion", "Backward motion pass used by denoiser"),
    ('DENOISING_SPECULAR_MOTION', "Denoising Specular Motion", "Specular motion pass used by denoiser"),
    ('SAMPLE_COUNT', "Sample Count", "Per-pixel number of samples"),
)

enum_view3d_debug_render_pass = (
    ('MOTION', "Vector", "Show motion vectors"),

    ('VOLUME_SCATTER', "Volume Scatter", "Show the contribution of scattered ray in volume"),
    ('VOLUME_TRANSMIT', "Volume Transmit", "Show the contribution of transmitted ray in volume"),
    ('VOLUME_MAJORANT', "Volume Majorant", "Show the majorant transmittance of the volume")
)

enum_guiding_distribution = (
    ('PARALLAX_AWARE_VMM', "Parallax-Aware VMM", "Use Parallax-aware von Mises-Fisher models as directional distribution", 0),
    ('DIRECTIONAL_QUAD_TREE', "Directional Quad Tree", "Use Directional Quad Trees as directional distribution", 1),
    ('VMM', "VMM", "Use von Mises-Fisher models as directional distribution", 2),
)

enum_guiding_directional_sampling_types = (
    ('MIS',
     "Diffuse Product MIS",
     "Guided diffuse BSDF component based on the incoming light distribution and the cosine product (closed form product)",
     0),
    ('RIS',
     "Re-sampled Importance Sampling",
     "Perform RIS sampling to guided based on the product of the incoming light distribution and the BSDF",
     1),
    ('ROUGHNESS',
     "Roughness-based",
     "Adjust the guiding probability based on the roughness of the material components",
     2),
)


def enum_openimagedenoise_denoiser(self, context):
    import _neural_render
    if _neural_render.with_openimagedenoise:
        return [('OPENIMAGEDENOISE', "OpenImageDenoise",
                 n_("Use Intel OpenImageDenoise AI denoiser"), 4)]
    return []


def enum_dlss_denoiser(self, context):
    import _neural_render
    if _neural_render.with_dlss and (not context or bool(
            context.preferences.addons[__package__].preferences.get_devices_for_type('CUDA'))):
        return [('DLSS', "DLSS",
                 n_("Use NVIDIA DLSS Ray Reconstruction"), 8)]
    return []


def enum_optix_denoiser(self, context):
    if not context or bool(context.preferences.addons[__package__].preferences.get_devices_for_type('OPTIX')):
        return [('OPTIX', "OptiX", n_(
            "Use the OptiX AI denoiser with GPU acceleration, only available on NVIDIA GPUs when configured in the system tab in the user preferences"), 2)]
    return []


def enum_preview_denoiser(self, context):
    optix_items = enum_optix_denoiser(self, context)
    oidn_items = enum_openimagedenoise_denoiser(self, context)
    dlss_items = enum_dlss_denoiser(self, context)

    # Falcon Cycles-expansion: no "Automatic" (本人 11-13: what runs must be visible). Files that stored it
    # are set to OpenImageDenoise when opened (version_update.py).
    items = []
    if not (len(optix_items) or len(oidn_items) or len(dlss_items)):
        items = [('AUTO', "None", n_("Blender was compiled without a viewport denoiser"), 0)]

    items += optix_items
    items += oidn_items
    items += dlss_items
    return items


def enum_denoiser(self, context):
    items = []
    items += enum_optix_denoiser(self, context)
    items += enum_openimagedenoise_denoiser(self, context)
    # Falcon Cycles-expansion: DLSS Ray Reconstruction also for the final render.
    items += enum_dlss_denoiser(self, context)
    return items


enum_denoising_input_passes = (
    ('RGB', "None", "Do not use utility passes for denoising", 1),
    ('RGB_ALBEDO', "Albedo", "Use albedo pass for denoising", 2),
    ('RGB_ALBEDO_NORMAL', "Albedo and Normal", "Use albedo and normal passes for denoising", 3),
)

enum_denoising_prefilter = (
    ('NONE',
     "None",
     "No prefiltering, use when guiding passes are noise-free",
     1),
    ('FAST',
     "Fast",
     "Denoise color and guiding passes together. Improves quality when guiding passes are noisy using least amount of extra processing time",
     2),
    ('ACCURATE',
     "Accurate",
     "Prefilter noisy guiding passes before denoising color. Improves quality when guiding passes are noisy using extra processing time",
     3),
)

enum_denoising_quality = (
    ('HIGH',
     "High",
     "High quality",
     1),
    ('BALANCED',
     "Balanced",
     "Balanced between performance and quality",
     2),
    ('FAST',
     "Fast",
     "High performance",
     3),
)
enum_denoising_upscale_quality = (
    ('NONE',
     "None",
     "Highest quality without upscaling",
     0),
    ('QUALITY',
     "Quality",
     "Offers higher image quality than balanced mode",
     1),
    ('BALANCED',
     "Balanced",
     "Offers both optimized performance and image quality",
     2),
    ('PERFORMANCE',
     "Performance",
     "Offers a higher performance boost than balanced mode",
     3),
    ('ULTRA_PERFORMANCE',
     "Ultra Performance",
     "Offers the highest performance boost",
     4),
)

enum_direct_light_sampling_type = (
    ('MULTIPLE_IMPORTANCE_SAMPLING',
     "Multiple Importance Sampling",
     "Multiple importance sampling is used to combine direct light contributions from next-event estimation and forward path tracing",
     0),
    ('FORWARD_PATH_TRACING',
     "Forward Path Tracing",
     "Direct light contributions are only sampled using forward path tracing",
     1),
    ('NEXT_EVENT_ESTIMATION',
     "Next-Event Estimation",
     "Direct light contributions are only sampled using next-event estimation",
     2),
)


def update_render_passes(self, context):
    view_layer = context.view_layer
    view_layer.update_render_passes()


def update_render_engine(self, context):
    scene = context.scene
    scene.update_render_engine()


def update_world(self, context):
    # Force a depsgraph update, because add-on properties don't.
    # (at least not from the UI, see #138071)
    context.scene.world.update_tag()


def set_transform_preview_pause(self, value, current_value, is_set):
    warnings.warn(
        "'NeuralRenderRenderSettings.preview_pause' has no effect anymore and will "
        "be removed in a future version, use RegionView3D.pause_render instead",
        DeprecationWarning,
        stacklevel=2,
    )
    return value


def _light_mixer_update(self, context):
    from . import light_mixer
    light_mixer.rebuild(context.scene)


class NeuralRenderLightMixerItem(bpy.types.PropertyGroup):
    """Falcon Light Mixer: the gain and color of one light group (light_mixer.py)."""
    gain: FloatProperty(
        name="Gain",
        description="Multiplier on the light of this group, applied after rendering",
        min=0.0, soft_max=10.0,
        default=1.0,
        update=_light_mixer_update,
    )
    color: FloatVectorProperty(
        name="Color",
        description="Tint on the light of this group, applied after rendering",
        subtype='COLOR', size=3, min=0.0, soft_max=1.0,
        default=(1.0, 1.0, 1.0),
        update=_light_mixer_update,
    )


def _use_bidirectional_update(_self, context):
    # The Caustics items of the Principled BSDF follow (fake_fast_caustics_node.py).
    from . import fake_fast_caustics_node
    fake_fast_caustics_node.sync_principled_bidirectional(context.scene)


def _bidirectional_mode_update(self, _context):
    mode = self.bidirectional_mode
    if mode == 'AUTO':
        self.use_bidirectional_auto = True
        self.use_bidirectional_light_tracing = True
        self.use_bidirectional_photon_mapping = True
    elif mode == 'BOTH':
        self.use_bidirectional_auto = False
        self.use_bidirectional_light_tracing = True
        self.use_bidirectional_photon_mapping = True
    elif mode == 'LIGHT_TRACING':
        self.use_bidirectional_auto = False
        self.use_bidirectional_light_tracing = True
        self.use_bidirectional_photon_mapping = False
    elif mode == 'PHOTON_MAPPING':
        self.use_bidirectional_auto = False
        self.use_bidirectional_light_tracing = False
        self.use_bidirectional_photon_mapping = True


# 11-23 本人「モード自動はいらない、というかモードはいるの…？方式にまとめて」「チェックも消して 1 つに」:
# the Caustics panel shows one Method. It reads and writes the settings the render already uses
# (use_bidirectional, the light tracing / photon mapping switches, caustics_unidir_mode), so old files
# and presets keep working and nothing has to be moved. Automatic is gone (blender/sync.cpp).
_CAUSTICS_METHODS = ('MNEE', 'SMS', 'LIGHT_TRACING', 'PHOTON_MAPPING', 'BOTH')


def _caustics_method_get(self):
    if self.use_bidirectional:
        lt = self.use_bidirectional_light_tracing
        pm = self.use_bidirectional_photon_mapping
        if lt and not pm:
            return 2
        if pm and not lt:
            return 3
        return 4
    return 1 if self.caustics_unidir_mode == 'SMS' else 0


def _caustics_method_set(self, value):
    method = _CAUSTICS_METHODS[value]
    if method in {'MNEE', 'SMS'}:
        self.caustics_unidir_mode = method
        self.use_bidirectional = False
        return
    self.use_bidirectional_auto = False
    self.use_bidirectional_light_tracing = method in {'LIGHT_TRACING', 'BOTH'}
    self.use_bidirectional_photon_mapping = method in {'PHOTON_MAPPING', 'BOTH'}
    self.bidirectional_mode = method
    self.use_bidirectional = True


def _caustics_method_update(_self, context):
    # As for the Bidirectional checkbox it replaces: the Caustics items of the Principled BSDF follow.
    from . import fake_fast_caustics_node
    fake_fast_caustics_node.sync_principled_bidirectional(context.scene)


class NeuralRenderRenderSettings(bpy.types.PropertyGroup):
    __slots__ = ()

    device: EnumProperty(
        name="Device",
        description="Device mode to use for rendering (GPU only, CPU, or GPU + CPU)",
        items=enum_devices,
        default='GPU',
        update=update_render_passes,
    )
    shading_system: BoolProperty(
        name="Open Shading Language",
        description="Use Open Shading Language",
    )

    preview_pause: BoolProperty(
        name="Pause Preview",
        description="Deprecated, this has no effect anymore. Use RegionView3D.pause_render instead",
        set_transform=set_transform_preview_pause,
    )

    use_denoising: BoolProperty(
        name="Use Denoising",
        description="Denoise the rendered image",
        default=True,
        update=update_render_passes,
    )
    denoiser: EnumProperty(
        name="Denoiser",
        description="Denoise the image with the selected denoiser. "
        "For denoising the image after rendering",
        items=enum_denoiser,
        default=4,  # Use integer to avoid error in builds without OpenImageDenoise.
        update=update_render_passes,
    )
    denoising_prefilter: EnumProperty(
        name="Denoising Prefilter",
        description="Prefilter noisy guiding (albedo and normal) passes to improve denoising quality when using OpenImageDenoise",
        items=enum_denoising_prefilter,
        default='ACCURATE',
    )
    denoising_quality: EnumProperty(
        name="Denoising Quality",
        description="Overall denoising quality when using OpenImageDenoise",
        items=enum_denoising_quality,
        default='HIGH',
    )
    denoising_input_passes: EnumProperty(
        name="Denoising Input Passes",
        description="Passes used by the denoiser to distinguish noise from shader and geometry detail",
        items=enum_denoising_input_passes,
        default='RGB_ALBEDO_NORMAL',
    )
    # 11-21 本人「最初からモデルはFでE,Dを別選択肢として出しておきたい」(integrator/denoiser_dlss.cpp).
    dlss_model: EnumProperty(
        name="Model",
        description="DLSS Ray Reconstruction model, for the render and the viewport",
        items=(
            ('F', "F", "Preset F (the SDK headers say it gives the default behavior, which NVIDIA may "
             "update)", 0),
            ('E', "E", "Preset E, the latest transformer model", 1),
            ('D', "D", "Preset D, the default transformer model", 2),
        ),
        default='F',
    )
    dlss_glass_matte: BoolProperty(
        name="Glass Matte Guides",
        description="Describe smooth glass to DLSS as a plain rough surface (the guide passes stop "
        "at the first surface and glass gets constant gray guides), so the glass is smoothed instead "
        "of keeping the noise of what is seen through it. As in Falcon v4",
        default=False,
    )
    dlss_glass_through: EnumProperty(
        name="Glass Through Guides",
        description="What the guide passes tell DLSS about glass: the surface seen through it, "
        "taken from the samples that refracted only (no noise from the reflect / refract pick)",
        items=(
            ('OFF', "Off", "The guides of the glass as Cycles writes them"),
            ('ALBEDO_NORMAL', "Albedo and Normal",
             "Albedo and normal of what is seen through the glass; the glass keeps its own "
             "roughness and specular albedo"),
            ('REPLACE', "Replace Surface",
             "Also the roughness and specular albedo of what is seen through the glass"),
            ('REPLACE_REFLECT', "Replace Surface and Reflection",
             "As Replace Surface, plus the glass's own reflection in the specular albedo"),
        ),
        # 11-16 本人「通り抜けデフォルトで有効にしてほしい」: Albedo and Normal (11-13: as good as Replace,
        # less grain on glass, the same speed).
        default='ALBEDO_NORMAL',
    )
    dlss_preroll_passes: IntProperty(
        name="Accumulation Renders",
        description="When the DLSS history is empty (the first frame of a render, or after a camera "
        "switch or a jump in frames), render the frame this many extra times with other samples "
        "and discard them before the kept image, so DLSS starts from a history. 0 disables it",
        min=0, max=16, default=2,
    )
    denoising_use_gpu: BoolProperty(
        name="Denoise on GPU",
        description="Perform denoising on GPU devices configured in the system tab in the user preferences. This is significantly faster than on CPU, but requires additional GPU memory. When large scenes need more GPU memory, this option can be disabled",
        default=False,
    )

    use_preview_denoising: BoolProperty(
        name="Use Viewport Denoising",
        description="Denoise the image in the 3D viewport",
        default=False,
    )
    preview_denoiser: EnumProperty(
        name="Viewport Denoiser",
        description="Denoise the image after each preview update with the selected denoiser",
        items=enum_preview_denoiser,
        default=4,  # OpenImageDenoise. Use integer to avoid error in builds without OpenImageDenoise.
    )
    preview_denoising_prefilter: EnumProperty(
        name="Viewport Denoising Prefilter",
        description="Prefilter noisy guiding (albedo and normal) passes to improve denoising quality when using OpenImageDenoise",
        items=enum_denoising_prefilter,
        default='FAST',
    )
    preview_denoising_quality: EnumProperty(
        name="Viewport Denoising Quality",
        description="Overall denoising quality when using OpenImageDenoise",
        items=enum_denoising_quality,
        default='BALANCED',
    )
    preview_denoising_input_passes: EnumProperty(
        name="Viewport Denoising Input Passes",
        description="Passes used by the denoiser to distinguish noise from shader and geometry detail",
        items=enum_denoising_input_passes,
        default='RGB_ALBEDO',
    )
    preview_denoising_start_sample: IntProperty(
        name="Start Denoising",
        description="Sample to start denoising the preview at",
        min=0, max=(1 << 24),
        default=1,
    )
    preview_denoising_use_gpu: BoolProperty(
        name="Denoise Preview on GPU",
        description="Perform denoising on GPU devices configured in the system tab in the user preferences. This is significantly faster than on CPU, but requires additional GPU memory. When large scenes need more GPU memory, this option can be disabled",
        default=True,
    )
    # Falcon Cycles-expansion (11-14 本人「レンダリングもアップスケールモード追加してほしい」): the DLSS
    # upscaling of final renders (blender/sync.cpp get_denoise_params()). Default None: full resolution.
    denoising_upscale_quality: EnumProperty(
        name="Render Denoising Upscale Quality",
        description="Overall upscale factor and denoising quality when using DLSS in final renders. "
        "The path tracing runs at a lower resolution and DLSS reconstructs the full one. "
        "Glass Samples and bidirectional light tracing are not used while upscaling",
        items=enum_denoising_upscale_quality,
        default='NONE',
    )
    preview_denoising_upscale_quality: EnumProperty(
        name="Viewport Denoising Upscale Quality",
        description="Overall upscale factor and denoising quality when using DLSS",
        items=enum_denoising_upscale_quality,
        default='BALANCED',
    )

    samples: IntProperty(
        name="Samples",
        description="Number of samples to render for each pixel",
        min=1, max=(1 << 24),
        default=4096,
    )
    # Falcon NR 11-12 (本人「ガラスも本数は8より小さくて良い」・「空いてたら進めて」): v4's glass samples. The
    # pixels whose camera ray first hits glass go on to this many samples, the rest stop at Samples
    # (blender/sync.cpp → Integrator::nr_glass_samples). Measured 11-12 with ref 4096: the glass
    # error keeps falling with more samples (16 → 256: 0.0062 → 0.0028), so it is noise, not DLSS.
    # 11-14 本人「１コマあたりのパスを減らすならガラスは対象にせず非ガラスに対して使いたい、設定した光線の1/2ずつ落と
    # して1になるようにしたい」(blender/session.cpp BlenderSession::render()).
    use_neural_halve_samples: BoolProperty(
        name="Halve Samples Each Frame",
        description="Final renders with DLSS: the frames after the first one and after each cut lean "
        "on the DLSS history, so the pixels with no glass get half the samples of the frame before, "
        "down to 1 (8, 4, 2, 1, ...). Glass pixels keep Glass Samples every frame",
        default=False,
    )
    glass_samples: IntProperty(
        name="Glass Samples",
        description="Samples of the pixels whose camera ray first hits glass, in final renders. "
        "The other pixels stop at Samples. Not above Samples turns it off",
        min=0, soft_max=256, max=(1 << 24),
        default=0,
    )
    preview_samples: IntProperty(
        name="Viewport Samples",
        description="Number of samples to render in the viewport, unlimited if 0",
        min=0,
        soft_min=1,
        max=(1 << 24),
        default=1024,
    )
    # Falcon Neural Rendering viewport (from v4, 11-14 本人「1から仕組みを移して」): with the DLSS viewport
    # denoiser, the viewport renders frames of these counts, moving or still, up to its own Max Samples
    # (session/session.cpp Session::update_neural_viewport_samples(), integrator/render_scheduler.cpp).
    # v4: 10-29 本人「ビューポートに別の 4 項目」「Cycles とニューラルレンダリングのサンプルの項目ってわけられる？」
    # 「履歴って ON OFF できる？」「直近 1 秒分だけ使う」.
    neural_viewport_samples: IntProperty(
        name="Samples per Frame",
        description="DLSS viewport: samples per pixel of each frame, moving or still. While still, "
        "frames go on up to Max Samples",
        min=1, soft_max=16, max=4096,
        default=3,
    )
    neural_viewport_glass_samples: IntProperty(
        name="Glass Samples per Frame",
        description="DLSS viewport: samples of the pixels whose camera ray first hits glass, in each "
        "frame. 0 or not above Samples per Frame turns it off. Not used with History off, nor with an "
        "upscaling DLSS",
        min=0, soft_max=64, max=4096,
        default=16,
    )
    # 11-14 本人「任意でいいや、蓄積は継続で」: optional, the DLSS history is kept through it.
    neural_viewport_moving_samples: IntProperty(
        name="Samples per Frame While Moving",
        description="DLSS viewport: samples per pixel of the frames begun while the view keeps changing "
        "(playback, navigation, edits; until 0.3 s after the last change), so more frames are complete "
        "before the next change and build the DLSS history. 0 uses Samples per Frame all the time. "
        "The history is kept",
        min=0, soft_max=16, max=4096,
        default=0,
    )
    neural_viewport_max_samples: IntProperty(
        name="Max Samples",
        description="DLSS viewport: once still, go on rendering frames up to this many samples in "
        "all, then stop (0 = no end). The Viewport Samples above are not used with DLSS",
        min=0, soft_max=1024, max=(1 << 24),
        default=32,
    )
    use_neural_viewport_history: BoolProperty(
        name="History",
        description="DLSS viewport: let DLSS carry its history from frame to frame. Off clears the "
        "history every frame, so a move leaves no ghost, and adds the samples up in the frame while the "
        "view is still; the glass samples are not used then, and grain or flicker may increase",
        default=True,
    )
    # 11-14 本人「ライトパスはチェック項目作って外れている間はこっちで調整した値にしたい」(値は「Falcon が NR 用に
    # 決める」): off = Falcon's bounces (blender/sync.h NeuralViewportLightPaths), on = the scene's.
    use_neural_viewport_scene_light_paths: BoolProperty(
        name="Scene Light Paths",
        description="DLSS viewport: use the scene's Light Paths. Off uses the bounces Falcon chose for "
        "the DLSS viewport (shown below). The render always uses the scene's Light Paths",
        default=False,
    )

    use_sample_subset: BoolProperty(
        name="Use Sample Subset",
        description="Render a subset of the specified max samples. Typically used for distributed rendering across multiple devices",
        default=False,
    )

    sample_offset: IntProperty(
        name="Sample Subset Offset",
        description="0-based index of sample to start rendering from",
        min=0, max=(1 << 24),
        default=0,
    )

    sample_subset_length: IntProperty(
        name="Sample Subset Length",
        description="The number of samples to render in this subset",
        min=1, max=(1 << 24),
        default=2048,
    )

    time_limit: FloatProperty(
        name="Time Limit",
        description="Limit the render time (excluding synchronization time). "
        "Zero disables the limit",
        min=0.0,
        default=0.0,
        step=100.0,
        unit='TIME_ABSOLUTE',
    )

    sampling_pattern: EnumProperty(
        name="Sampling Pattern",
        description="Random sampling pattern used by the integrator",
        items=enum_sampling_pattern,
        default=5,
    )

    scrambling_distance: FloatProperty(
        name="Scrambling Distance",
        default=1.0,
        min=0.0,
        soft_max=1.0,
        description="Reduce randomization between pixels to improve GPU rendering performance, at the cost of possible rendering artifacts if set too low",
    )
    preview_scrambling_distance: BoolProperty(
        name="Scrambling Distance viewport",
        default=False,
        description="Uses the Scrambling Distance value for the viewport. Faster but may flicker",
    )

    auto_scrambling_distance: BoolProperty(
        name="Automatic Scrambling Distance",
        default=False,
        description="Automatically reduce the randomization between pixels to improve GPU rendering performance, at the cost of possible rendering artifacts",
    )

    use_layer_samples: EnumProperty(
        name="Layer Samples",
        description="How to use per view layer sample settings",
        items=enum_use_layer_samples,
        default='USE',
    )

    light_sampling_threshold: FloatProperty(
        name="Light Sampling Threshold",
        description="Probabilistically terminate light samples when the light contribution is below this threshold (more noise but faster rendering). "
        "Zero disables the test and never ignores lights",
        min=0.0,
        max=1.0,
        default=0.01,
    )

    use_adaptive_sampling: BoolProperty(
        name="Use Adaptive Sampling",
        description="Automatically reduce the number of samples per pixel based on estimated noise level",
        default=True,
    )
    adaptive_threshold: FloatProperty(
        name="Adaptive Sampling Threshold",
        description="Noise level step to stop sampling at, lower values reduce noise at the cost of render time. Zero for automatic setting based on number of AA samples",
        min=0.0,
        max=1.0,
        soft_min=0.001,
        default=0.01,
        precision=4,
    )
    adaptive_min_samples: IntProperty(
        name="Adaptive Min Samples",
        description="Minimum AA samples for adaptive sampling, to discover noisy features before stopping sampling. Zero for automatic setting based on noise threshold",
        min=0,
        max=4096,
        default=0,
    )

    use_preview_adaptive_sampling: BoolProperty(
        name="Use Adaptive Sampling",
        description="Automatically reduce the number of samples per pixel based on estimated noise level, for viewport renders",
        default=True,
    )
    preview_adaptive_threshold: FloatProperty(
        name="Adaptive Sampling Threshold",
        description="Noise level step to stop sampling at, lower values reduce noise at the cost of render time. Zero for automatic setting based on number of AA samples, for viewport renders",
        min=0.0,
        max=1.0,
        soft_min=0.001,
        default=0.1,
        precision=4,
    )
    preview_adaptive_min_samples: IntProperty(
        name="Adaptive Min Samples",
        description="Minimum AA samples for adaptive sampling, to discover noisy features before stopping sampling. Zero for automatic setting based on noise threshold, for viewport renders",
        min=0,
        max=4096,
        default=0,
    )

    direct_light_sampling_type: EnumProperty(
        name="Direct Light Sampling",
        description="The type of strategy used for sampling direct light contributions",
        items=enum_direct_light_sampling_type,
        default='MULTIPLE_IMPORTANCE_SAMPLING',
    )

    use_light_tree: BoolProperty(
        name="Light Tree",
        description="Sample multiple lights more efficiently based on estimated contribution at every shading point",
        default=True,
    )

    min_light_bounces: IntProperty(
        name="Min Light Bounces",
        description="Minimum number of light bounces. Setting this higher reduces noise in the first bounces, "
        "but can also be less efficient for more complex geometry like curves and volumes",
        min=0, max=1024,
        default=0,
    )
    min_transparent_bounces: IntProperty(
        name="Min Transparent Bounces",
        description="Minimum number of transparent bounces. Setting this higher reduces noise in the first bounces, "
        "but can also be less efficient for more complex geometry like curves and volumes",
        min=0, max=1024,
        default=0,
    )

    caustics_reflective: BoolProperty(
        name="Reflective Caustics",
        description="Use reflective caustics, resulting in a brighter image (more noise but added realism)",
        default=True,
    )

    caustics_refractive: BoolProperty(
        name="Refractive Caustics",
        description="Use refractive caustics, resulting in a brighter image (more noise but added realism)",
        default=True,
    )

    blur_glossy: FloatProperty(
        name="Filter Glossy",
        description="Adaptively blur glossy shaders and image textures after blurry bounces, "
        "to reduce noise and improve texture cache efficiency at the cost of accuracy. Lower "
        "this value to render caustics",
        min=0.0, max=10.0,
        default=1.0,
    )

    # Falcon Cycles-expansion: bidirectional light transport (intern/neural_render/integrator/bidirectional.h).
    # The strategies are turned on one by one; the ones not implemented yet render as plain path tracing.
    # Falcon Cycles-expansion render mode (11-14 本人「デバイスの下にモードを置いてNRとExpansionをせんたく
    # できるようにしたい」「Expansionはいつもどおりのcyclesのパネルに戻るけど双方向が使えたり(NRも同様)」):
    # blender/sync.h falcon_nr_mode(). The item numbers are read by the C++ side (EXPANSION 0, NR 1).
    # 11-15 本人「レンダリングで無制限レンダリングという項目 機能するにはデノイザーを切る必要あり」
    # (blender/sync.cpp get_session_params()).
    # Falcon Light Mixer (light_mixer.py, 11-15 本人「1~3を入れてみて」).
    use_light_mixer: BoolProperty(
        name="Light Mixer",
        description="Change the strength and color of each light group after rendering, in the "
        "compositor, without rendering again",
        default=False,
        update=_light_mixer_update,
    )
    light_mixer: CollectionProperty(type=NeuralRenderLightMixerItem)
    use_unlimited_render: BoolProperty(
        name="Unlimited",
        description="Final renders go on adding samples until stopped (Esc keeps the image so far), "
        "or until the Time Limit when it is set. Only without denoising, which runs once at the end "
        "of a render",
        default=False,
    )
    # 11-22 本人「レンダリングするときの項目に表示するかしないかを選択できるようにしたい」
    display_update: EnumProperty(
        name="Progress Display",
        description="How a final render shows the image while it renders",
        items=(
            ('AUTO', "Automatic", "Update the image every few seconds, as Cycles does"),
            ('OFF', "Off", "Show the image only when the render ends, and schedule the work as a "
             "command-line render does"),
            ('SAMPLES', "Every N Samples", "Update the image after every given number of samples. "
             "Small numbers update smoothly, at some cost in speed"),
        ),
        default='AUTO',
    )
    display_update_samples: IntProperty(
        name="Samples per Update",
        description="Samples rendered between two updates of the image",
        min=1, max=4096, soft_max=256, default=16,
    )
    # Falcon cycles-cluster (2026-11-23 本人「オンオフで切り替えれるように」「一時的に新規項目追加して
    # そこで管理」「距離によるクラスターの調整や制限ポリゴン数を自由に」). Read by blender/sync.cpp;
    # FALCON_CLUSTER_LOD in the environment still wins (test scripts).
    falcon_cluster_lod: BoolProperty(
        name="Clusters",
        description="Replace the triangles of static meshes by a cut of their cluster tree, coarser "
        "where the error is not seen on screen (fewer triangles, less memory and a faster BVH)",
        default=False,
    )
    falcon_cluster_lod_pixels: FloatProperty(
        name="Allowed Error",
        description="Largest error of the simplified shape on screen, in pixels. Smaller keeps more "
        "triangles",
        min=0.05, soft_max=16.0, max=256.0, default=1.0, precision=2,
        subtype='PIXEL',
    )
    falcon_cluster_lod_use_distance: BoolProperty(
        name="Distance Limits",
        description="Keep everything near the camera at full detail and let far things be coarser",
        default=False,
    )
    falcon_cluster_lod_near: FloatProperty(
        name="Full Detail Within",
        description="Everything nearer than this to the camera keeps all its triangles (0 = off)",
        min=0.0, soft_max=100.0, default=0.0,
        subtype='DISTANCE',
    )
    falcon_cluster_lod_far: FloatProperty(
        name="Coarser Beyond",
        description="Everything farther than this from the camera may have up to the far error "
        "(0 = off)",
        min=0.0, soft_max=1000.0, default=0.0,
        subtype='DISTANCE',
    )
    falcon_cluster_lod_far_pixels: FloatProperty(
        name="Far Error",
        description="Allowed error in pixels beyond the far distance",
        min=0.05, soft_max=256.0, max=4096.0, default=32.0, precision=1,
        subtype='PIXEL',
    )
    falcon_cluster_lod_use_limit: BoolProperty(
        name="Triangle Limit",
        description="Widen the allowed error until all meshes together fit in the triangle limit",
        default=False,
    )
    falcon_cluster_lod_max_triangles: IntProperty(
        name="Max Triangles",
        description="Most triangles of all meshes together (each mesh counted once, instances not "
        "counted)",
        min=1000, soft_max=50000000, default=1000000,
    )
    falcon_cluster_lod_live: BoolProperty(
        name="Viewport: Cut Again on Camera Move",
        description="In the viewport, cut the meshes again for the new camera once it stops",
        default=True,
    )
    falcon_cluster_lod_live_samples: IntProperty(
        name="After Samples",
        description="Samples the viewport renders after the camera stopped before cutting again",
        min=1, soft_max=64, max=4096, default=4,
    )
    falcon_cluster_lod_live_move: FloatProperty(
        name="Camera Move",
        description="Cut again when the camera moved more than this",
        min=0.0, soft_max=10.0, default=0.05,
        subtype='DISTANCE',
    )
    falcon_cluster_lod_normal: FloatProperty(
        name="Normal Weight",
        description="How much the shading normal counts when simplifying (relative to the size of "
        "each merged group). Higher keeps the reflections of smooth shiny surfaces. Rebuilds the trees",
        min=0.0, soft_max=4.0, default=0.5,
    )
    falcon_mode: EnumProperty(
        name="Mode",
        description="How Cycles-expansion renders",
        items=(
            ('EXPANSION', "Expansion",
             "Cycles with Falcon's additions (bidirectional light transport and more), with the usual "
             "Cycles sampling and denoising settings", 0),
            ('NR', "Neural Rendering",
             "Built on DLSS Ray Reconstruction: few samples a frame, extra samples on glass, and the DLSS "
             "history carries the image. The render and the viewport always denoise with DLSS", 1),
        ),
        default='EXPANSION',
    )
    use_bidirectional: BoolProperty(
        name="Bidirectional",
        description="Add paths that start at the lights to the camera paths, "
        "with the mode chosen below",
        default=False,
        update=_use_bidirectional_update,
    )
    bidirectional_mode: EnumProperty(
        name="Mode",
        description="Bidirectional caustic rendering mode",
        items=(
            ('AUTO', "Automatic",
             "Use Light Tracing and Photon Mapping, stopping techniques that add next to nothing"),
            ('BOTH', "Light Tracing + Photon Mapping",
             "Always use both Light Tracing and Photon Mapping"),
            ('LIGHT_TRACING', "Light Tracing",
             "Use Light Tracing only (diffuse caustics and volume light shafts)"),
            ('PHOTON_MAPPING', "Photon Mapping",
             "Use Photon Mapping only (caustics seen through glass or water)"),
        ),
        default='AUTO',
        update=_bidirectional_mode_update,
    )
    # 11-15 本人「自動っていう項目を作って有効時は欄は消して自動で対応、外してる間はパネルを戻して細かくかえれる
    # ようにしたい」(scene/integrator.cpp, integrator/path_trace_work_gpu.cpp).
    use_bidirectional_auto: BoolProperty(
        name="Automatic",
        description="Let Falcon choose the bidirectional techniques, and stop the ones that add next to "
        "nothing to the image after the first sample (the render then takes no longer than without). "
        "Off shows the techniques to choose by hand",
        default=True,
    )
    # 11-15 本人「フォトンマッピングの量や強さの簡易的な調整…は項目が欲しい」(kernel/integrator/photon_map.h).
    bidirectional_photons: IntProperty(
        name="Photons",
        description="Light paths of the photon pass at the start of each frame (photon mapping, for the "
        "caustics seen through glass or water). More gives smoother, sharper caustics and uses more "
        "memory (48 bytes a photon)",
        min=0, soft_min=10000, soft_max=10000000, max=100000000,
        default=1000000,
    )
    bidirectional_photon_strength: FloatProperty(
        name="Strength",
        description="Multiplier on the caustics, from light tracing and from photon mapping (1 is "
        "physically correct; higher values allow stylized brightening)",
        min=0.0, soft_max=100.0, max=10000.0,
        default=1.0,
    )
    # 11-18 本人「折り返しの量は増やすと重いから維持しつつ強度を上げて欲しい、範囲も」(kernel/integrator/photon_map.h,
    # shade_surface.h).
    bidirectional_caustic_spread: FloatProperty(
        name="Caustic Spread",
        description="Widens the caustics, from photon mapping (a wider gather) and from light tracing "
        "(spread over the nearby pixels), keeping their light. 1 is physically correct; the bounces "
        "and the time stay the same",
        min=0.1, soft_max=10.0, max=100.0,
        default=1.0,
    )
    use_bidirectional_light_tracing: BoolProperty(
        name="Light Tracing",
        description="Connect light subpaths to the camera and to the camera paths (bidirectional path tracing)",
        default=True,
    )
    use_bidirectional_photon_mapping: BoolProperty(
        name="Photon Mapping",
        description="Trace photons from the lights and gather them on the camera paths (caustics)",
        default=True,
    )
    use_bidirectional_manifold: BoolProperty(
        name="Manifold Walks",
        description="Find light paths through chains of specular surfaces (in place of manifold next event estimation)",
        default=False,
    )
    bidirectional_max_light_bounces: IntProperty(
        name="Light Bounces",
        description="Maximum number of bounces of the paths that start at the lights (photons and "
        "light tracing); the Light Paths bounces stop them too",
        min=0, soft_max=32, max=4096,
        default=8,
    )
    use_bidirectional_photon_cache: BoolProperty(
        name="Keep Photon Map",
        description="Reuse the built photon map while only the camera moves; rebuilds automatically "
        "when objects, lights, or materials change",
        default=True,
    )
    # 11-21 本人「エクステンションはオーバーライトに変更で折り返しの見た目がはっきりするなどの見た目重視が
    # かのうにできるようにしたい」(kernel/integrator/photon_map.h, shade_surface.h).
    use_bidirectional_extensions: BoolProperty(
        name="Override",
        description="Change the look of the caustics from photon mapping (strength, fold lines, "
        "glow, color split), away from the physically correct result. While on, the photons take "
        "the caustics seen directly too (light tracing keeps only the volumes). Off keeps it "
        "physically correct",
        default=False,
    )
    bidirectional_line_boost: FloatProperty(
        name="Line Boost",
        description="Brightens the caustics where the light crowds most (the fold lines and the "
        "focus), leaving the rest as it is. 0 is physically correct",
        min=0.0, soft_max=16.0, max=64.0,
        default=0.0,
    )
    bidirectional_sharpness: FloatProperty(
        name="Sharpness",
        description="Thinner fold lines (and more noise). 0 is physically correct",
        min=0.0, max=1.0,
        default=0.0,
        subtype='FACTOR',
    )
    bidirectional_glow: FloatProperty(
        name="Glow",
        description="Adds a soft glow around the caustics, this many times their light, without "
        "blurring the fold lines. 0 is physically correct",
        min=0.0, soft_max=20.0, max=1000.0,
        default=0.0,
    )
    # 11-21 本人「分散(マテリアルの分散とは別)RGBでの分離する方も使えるようにしたい」(photon_map.h).
    bidirectional_dispersion: FloatProperty(
        name="Dispersion",
        description="Splits the caustics into red, green and blue through glass, apart from the "
        "dispersion of the material: blue bends more, red less. 0 is physically correct",
        min=0.0, soft_max=5.0, max=50.0,
        default=0.0,
        subtype='FACTOR',
    )
    bidirectional_glow_radius: FloatProperty(
        name="Glow Radius",
        description="Width of the glow, in photon radii",
        min=1.0, soft_max=128.0, max=1024.0,
        default=8.0,
    )
    # 11-23 本人「折り返しが多いところに分散の効果をつけれるようにもしたい（チェック項目）」(kernel/integrator/photon_map.h).
    use_bidirectional_dispersion_folds: BoolProperty(
        name="Folds Only",
        description="Dispersion only where the light crowds (the fold lines and the focus), plain "
        "light elsewhere and in the glow",
        default=False,
    )
    caustics_method: EnumProperty(
        name="Method",
        description="How the caustics are rendered. MNEE and SMS start at the camera and need the "
        "Shadow Caustics settings on the objects and lights; Light Tracing and Photon Mapping start "
        "paths at the lights (bidirectional) and need no settings",
        items=(
            ('MNEE', "MNEE (Shadow Caustics)",
             "Blender's deterministic Manifold Next Event Estimation (smooth refractive casters)", 0),
            ('SMS', "SMS (Specular Manifold Sampling)",
             "Stochastic multi-seed Specular Manifold Sampling: supports reflective + refractive "
             "caustics, ripples/bump, glossy caustics, dispersion, and extended bounces", 1),
            ('LIGHT_TRACING', "Light Tracing",
             "Bidirectional: light paths connected to the camera (diffuse caustics and volume light "
             "shafts)", 2),
            ('PHOTON_MAPPING', "Photon Mapping",
             "Bidirectional: photons gathered on the camera paths (caustics seen through glass or "
             "water)", 3),
            ('BOTH', "Light Tracing + Photon Mapping",
             "Bidirectional: both Light Tracing and Photon Mapping", 4),
        ),
        get=_caustics_method_get,
        set=_caustics_method_set,
        update=_caustics_method_update,
    )
    caustics_unidir_mode: EnumProperty(
        name="Method",
        description="Unidirectional (camera-side) caustics method used when Bidirectional is off",
        items=(
            ('MNEE', "MNEE (Shadow Caustics)",
             "Blender's deterministic Manifold Next Event Estimation (smooth refractive casters)", 0),
            ('SMS', "SMS (Specular Manifold Sampling)",
             "Stochastic multi-seed Specular Manifold Sampling: supports reflective + refractive "
             "caustics, ripples/bump, glossy caustics, dispersion, and extended bounces", 1),
        ),
        default='SMS',
    )
    # 11-20 本人「MNEEとSMSは別で詳細を自由に設定できる方が良い」(kernel/integrator/mnee.h).
    # The defaults are the values the kernel had built in before.
    sms_max_iterations: IntProperty(
        name="Max Iterations",
        description="Newton iterations of each specular manifold walk of SMS. More finds caustics "
        "through harder shapes and takes longer",
        min=4, soft_max=64, max=128,
        default=24,
    )
    sms_cone_angle: FloatProperty(
        name="Cone Angle",
        description="Widest angle around the direction to the light in which SMS starts its walks "
        "(the narrow cone is about a third of it). Wider finds off-axis and reflective caustics",
        min=0.05, max=1.57,
        default=0.70,
        subtype='ANGLE',
    )
    sms_direct_ratio: FloatProperty(
        name="Direct Seed Ratio",
        description="Share of the SMS walks that start straight towards the light; the rest start "
        "in the cones",
        min=0.0, max=1.0,
        default=0.5,
        subtype='FACTOR',
    )
    mnee_max_iterations: IntProperty(
        name="Max Iterations",
        description="Newton iterations of each manifold walk of MNEE. More finds caustics through "
        "harder shapes and takes longer",
        min=4, soft_max=128, max=128,
        default=64,
    )
    mnee_solver_threshold: FloatProperty(
        name="Solver Threshold",
        description="How close a manifold walk of MNEE has to come to a valid path to be accepted. "
        "Larger accepts more paths, less exact",
        min=0.0001, soft_max=0.01, max=0.05,
        default=0.001,
        precision=4,
    )
    use_fast_caustics: BoolProperty(
        name="Fast Caustics",
        description="Fast analytic fake dispersion caustics through refractive/glass shadows "
        "(works in both viewport and final render, GPU and CPU)",
        default=False,
    )
    fast_caustics_strength: FloatProperty(
        name="Strength",
        description="Brightness multiplier of Fast Caustics",
        min=0.0, soft_max=4.0, max=16.0,
        default=1.5,
    )
    fast_caustics_dispersion: FloatProperty(
        name="Dispersion",
        description="RGB wavelength dispersion amount for rainbow caustic rings",
        min=0.0, soft_max=1.5, max=4.0,
        default=0.5,
    )
    fast_caustics_focus: FloatProperty(
        name="Focus",
        description="Sharpness of the caustic ring and focal highlight",
        min=0.0, soft_max=3.0, max=8.0,
        default=1.2,
    )
    fast_caustics_folds: IntProperty(
        name="Folds",
        description="Number of folded caustic rings (1 = single crisp cusp line, 2-4 = multi-ring bands)",
        min=1, max=4,
        default=2,
    )
    fast_caustics_ripple: FloatProperty(
        name="Ripple",
        description="Smooth procedural caustic wave/web modulation for water or textured glass",
        min=0.0, soft_max=1.0, max=2.0,
        default=0.0,
    )

    use_guiding: BoolProperty(
        name="Guiding",
        description="Use path guiding for sampling paths. Path guiding incrementally "
        "learns the light distribution of the scene and guides path into directions "
        "with high direct and indirect light contributions",
        default=False,
        update=update_render_passes,
    )

    use_deterministic_guiding: BoolProperty(
        name="Deterministic",
        description="Makes path guiding deterministic which means renderings will be "
        "reproducible with the same pixel values every time. This feature slows down "
        "training",
        default=True,
    )

    guiding_distribution_type: EnumProperty(
        name="Guiding Distribution Type",
        description="Type of representation for the guiding distribution",
        items=enum_guiding_distribution,
        default='PARALLAX_AWARE_VMM',
    )

    guiding_directional_sampling_type: EnumProperty(
        name="Directional Sampling Type",
        description="Type of the directional sampling used for guiding",
        items=enum_guiding_directional_sampling_types,
        default='RIS',
    )

    use_surface_guiding: BoolProperty(
        name="Surface Guiding",
        description="Use guiding when sampling directions on a surface",
        default=True,
    )

    surface_guiding_probability: FloatProperty(
        name="Surface Guiding Probability",
        description="The probability of guiding a direction on a surface",
        min=0.0, max=1.0,
        default=0.5,
    )

    use_volume_guiding: BoolProperty(
        name="Volume Guiding",
        description="Use guiding when sampling directions inside a volume",
        default=True,
    )

    guiding_training_samples: IntProperty(
        name="Training Samples",
        description="The maximum number of samples used for training path guiding. "
        "Higher samples lead to more accurate guiding, however may also unnecessarily slow "
        "down rendering once guiding is accurate enough. "
        "A value of 0 will continue training until the last sample",
        min=0,
        soft_min=1,
        default=128,
    )

    volume_guiding_probability: FloatProperty(
        name="Volume Guiding Probability",
        description="The probability of guiding a direction inside a volume",
        min=0.0, max=1.0,
        default=0.5,
    )

    use_guiding_direct_light: BoolProperty(
        name="Guide Direct Light",
        description="Consider the contribution of directly visible light sources during guiding",
        default=True,
    )

    use_guiding_mis_weights: BoolProperty(
        name="Use MIS Weights",
        description="Use the MIS weight to weight the contribution of directly visible light sources during guiding",
        default=True,
    )

    guiding_roughness_threshold: FloatProperty(
        name="Guiding Roughness Threshold",
        description="The minimal roughness value of a material to apply guiding",
        min=0.0, max=1.0,
        default=0.05,
    )

    max_bounces: IntProperty(
        name="Max Bounces",
        description="Total maximum number of bounces",
        min=0, max=1024,
        default=12,
    )

    diffuse_bounces: IntProperty(
        name="Diffuse Bounces",
        description="Maximum number of diffuse reflection bounces, bounded by total maximum",
        min=0, max=1024,
        default=4,
    )
    glossy_bounces: IntProperty(
        name="Glossy Bounces",
        description="Maximum number of glossy reflection bounces, bounded by total maximum",
        min=0, max=1024,
        default=4,
    )
    transmission_bounces: IntProperty(
        name="Transmission Bounces",
        description="Maximum number of transmission bounces, bounded by total maximum",
        min=0, max=1024,
        default=12,
    )
    volume_bounces: IntProperty(
        name="Volume Bounces",
        description="Maximum number of volumetric scattering events",
        min=0, max=1024,
        default=0,
    )

    transparent_max_bounces: IntProperty(
        name="Transparent Max Bounces",
        description="Maximum number of transparent bounces. This is independent of maximum number of other bounces",
        min=0, max=1024,
        default=8,
    )

    volume_step_rate: FloatProperty(
        name="Step Rate",
        description="Globally adjust detail for volume rendering, on top of automatically estimated step size. "
                    "Higher values reduce render time, lower values render with more detail",
        default=1.0,
        min=0.01, max=100.0, soft_min=0.1, soft_max=10.0, precision=2
    )
    volume_preview_step_rate: FloatProperty(
        name="Step Rate",
        description="Globally adjust detail for volume rendering, on top of automatically estimated step size. "
                    "Higher values reduce render time, lower values render with more detail",
        default=1.0,
        min=0.01, max=100.0, soft_min=0.1, soft_max=10.0, precision=2
    )
    volume_max_steps: IntProperty(
        name="Max Steps",
        description="Maximum number of steps through the volume before giving up, "
        "to avoid extremely long render times with big objects or small step sizes",
        default=1024,
        min=2, max=65536
    )

    volume_biased: BoolProperty(
        name="Biased",
        description="Default volume rendering uses null scattering, which is unbiased and has less artifacts, "
        "but could be noisier. Biased option uses ray marching, with controls for steps size and max steps",
        default=False,
    )

    dicing_rate: FloatProperty(
        name="Dicing Rate",
        description="Multiplier for per object adaptive subdivision size",
        min=0.1, max=1000.0, soft_min=0.5,
        default=1.0,
    )
    preview_dicing_rate: FloatProperty(
        name="Viewport Dicing Rate",
        description="Multiplier for per object adaptive subdivision size in the viewport",
        min=0.1, max=1000.0, soft_min=0.5,
        default=8.0,
    )

    max_subdivisions: IntProperty(
        name="Max Subdivisions",
        description="Stop subdividing when this level is reached even if the dicing rate would produce finer tessellation",
        min=0,
        max=16,
        default=12,
    )

    dicing_camera: PointerProperty(
        name="Dicing Camera",
        description="Camera to use as reference point when subdividing geometry, useful to avoid crawling "
        "artifacts in animations when the scene camera is moving",
        type=bpy.types.Object,
        poll=lambda self, obj: obj.type == 'CAMERA',
    )
    offscreen_dicing_scale: FloatProperty(
        name="Offscreen Dicing Scale",
        description="Multiplier for dicing rate of geometry outside of the camera view. The dicing rate "
        "of objects is gradually increased the further they are outside the camera view. "
        "Lower values provide higher quality reflections and shadows for off screen objects, "
        "while higher values use less memory",
        min=1.0, soft_max=25.0,
        default=4.0,
    )

    film_exposure: FloatProperty(
        name="Exposure",
        description="Image brightness scale",
        min=0.0, soft_max=2**10, max=2**32,
        default=1.0,
    )
    film_transparent_glass: BoolProperty(
        name="Transparent Glass",
        description="Render transmissive surfaces as transparent, for compositing glass over another background",
        default=False,
    )
    film_transparent_roughness: FloatProperty(
        name="Transparent Roughness Threshold",
        description="For transparent transmission, keep surfaces with roughness above the threshold opaque",
        min=0.0, max=1.0,
        default=0.1,
    )

    pixel_filter_type: EnumProperty(
        name="Filter Type",
        description="Pixel filter type",
        items=enum_filter_types,
        default='BLACKMAN_HARRIS',
    )

    filter_width: FloatProperty(
        name="Filter Width",
        description="Pixel filter width",
        min=0.01, max=10.0,
        default=1.5,
        subtype='PIXEL'
    )

    use_pixel_jitter: BoolProperty(
        name="Use Pixel Jitter",
        default=False,
    )

    seed: IntProperty(
        name="Seed",
        description="Seed value for integrator to get different noise patterns",
        min=0, max=2147483647,
        default=0,
    )

    use_animated_seed: BoolProperty(
        name="Use Animated Seed",
        description="Use different seed values (and hence noise patterns) at different frames",
        default=False,
    )

    sample_clamp_direct: FloatProperty(
        name="Clamp Direct",
        description="If non-zero, the maximum value for a direct sample, "
        "higher values will be scaled down to avoid too "
        "much noise and slow convergence at the cost of accuracy",
        min=0.0, max=1e8,
        default=0.0,
    )

    sample_clamp_indirect: FloatProperty(
        name="Clamp Indirect",
        description="If non-zero, the maximum value for an indirect sample, "
        "higher values will be scaled down to avoid too "
        "much noise and slow convergence at the cost of accuracy",
        min=0.0, max=1e8,
        default=10.0,
    )

    debug_bvh_type: EnumProperty(
        name="Viewport BVH Type",
        description="Choose between faster updates, or faster render",
        items=enum_bvh_types,
        default='DYNAMIC_BVH',
    )
    debug_use_spatial_splits: BoolProperty(
        name="Use Spatial Splits",
        description="Use BVH spatial splits: longer builder time, faster render",
        default=False,
    )
    debug_use_hair_bvh: BoolProperty(
        name="Use Curves BVH",
        description="Use special type BVH optimized for curves (uses more ram but renders faster)",
        default=True,
    )
    debug_use_compact_bvh: BoolProperty(
        name="Use Compact BVH",
        description="Use compact BVH structure (uses less ram but renders slower)",
        default=False,
    )
    debug_bvh_time_steps: IntProperty(
        name="BVH Time Steps",
        description="Split BVH primitives by this number of time steps to speed up render time in cost of memory",
        default=0,
        min=0, max=16,
    )

    bake_photon_gi: BoolProperty(
        name="Bake Photon GI",
        description="Falcon: a bake takes its indirect light from photon mapping (a "
        "final gather from the photons after the first bounce), which needs photon mapping on",
        default=False,
    )
    bake_spatial_cache: BoolProperty(
        name="Bake Spatial Cache",
        description="Falcon: a bake keeps the light leaving the surfaces in world-space "
        "cells, and the paths after the first bounce end on a cell that has enough samples",
        default=False,
    )
    bake_spatial_cache_cell: FloatProperty(
        name="Bake Spatial Cache Cell",
        description="Size of the cells of the bake's spatial cache",
        min=0.001, soft_max=0.5, default=0.03, subtype='DISTANCE',
    )
    bake_lightgroup_dir: StringProperty(
        name="Bake Light Group Folder",
        description="Falcon: when set, a bake also writes the light of each light group "
        "of the view layer to <folder>/Combined_<group>.f32, so that one bake gives every group",
        default="",
        subtype='DIR_PATH',
    )

    bake_type: EnumProperty(
        name="Bake Type",
        default='COMBINED',
        description="Type of pass to bake",
        items=(
            ('COMBINED', "Combined", "", 0),
            ('AO', "Ambient Occlusion", "", 1),
            ('SHADOW', "Shadow", "", 2),
            ('POSITION', "Position", "", 11),
            ('NORMAL', "Normal", "", 3),
            ('UV', "UV", "", 4),
            ('ROUGHNESS', "Roughness", "", 5),
            ('EMIT', "Emission", "", 6),
            ('ENVIRONMENT', "Environment", "", 7),
            ('DIFFUSE', "Diffuse", "", 8),
            ('GLOSSY', "Glossy", "", 9),
            ('TRANSMISSION', "Transmission", "", 10),
        ),
    )

    use_camera_cull: BoolProperty(
        name="Use Camera Cull",
        description="Allow objects to be culled based on the camera frustum",
        default=False,
    )

    camera_cull_margin: FloatProperty(
        name="Camera Cull Margin",
        description="Margin for the camera space culling",
        default=0.1,
        min=0.0, max=5.0,
        subtype='FACTOR'
    )

    use_distance_cull: BoolProperty(
        name="Use Distance Cull",
        description="Allow objects to be culled based on the distance from camera",
        default=False,
    )

    distance_cull_margin: FloatProperty(
        name="Cull Distance",
        description="Cull objects which are further away from camera than this distance",
        default=50,
        min=0.0,
        unit='LENGTH'
    )

    rolling_shutter_type: EnumProperty(
        name="Shutter Type",
        default='NONE',
        description="Type of rolling shutter effect matching CMOS-based cameras",
        items=(
            ('NONE', "None", "No rolling shutter effect used"),
            ('TOP', "Top-Bottom", "Sensor is being scanned from top to bottom")
            # TODO(seergey): Are there real cameras with different scanning direction?
        ),
    )

    rolling_shutter_duration: FloatProperty(
        name="Rolling Shutter Duration",
        description="Scanline \"exposure\" time for the rolling shutter effect",
        default=0.1,
        min=0.0, max=1.0,
        subtype='FACTOR',
    )

    texture_resolution: FloatProperty(
        name="Viewport Texture Resolution",
        default=1.0,
        description="Scale factor for texture resolution used by viewport rendering",
        min=0.00001, max=1.0,
        subtype='FACTOR',
    )

    texture_resolution_render: FloatProperty(
        name="Render Texture Resolution",
        default=1.0,
        description="Scale factor for texture resolution used by final rendering",
        min=0.00001, max=1.0,
        subtype='FACTOR',
    )

    texture_limit: EnumProperty(
        name="Viewport Texture Limit",
        default='OFF',
        description="Limit texture size used by viewport rendering",
        items=enum_texture_limit,
    )

    texture_limit_render: EnumProperty(
        name="Render Texture Limit",
        default='OFF',
        description="Limit texture size used by final rendering",
        items=enum_texture_limit,
    )

    use_fast_gi: BoolProperty(
        name="Fast GI Approximation",
        description="Approximate diffuse indirect light with background tinted ambient occlusion. "
                    "This provides fast alternative to full global illumination, for interactive viewport rendering or final renders with reduced quality",
        default=False,
    )

    fast_gi_method: EnumProperty(
        name="Fast GI Method",
        default='REPLACE',
        description="Fast GI approximation method",
        items=enum_fast_gi_method
    )

    ao_bounces: IntProperty(
        name="AO Bounces",
        default=1,
        description="After this number of light bounces, use approximate global illumination. 0 disables this feature",
        min=0, max=1024,
    )

    ao_bounces_render: IntProperty(
        name="AO Bounces Render",
        default=1,
        description="After this number of light bounces, use approximate global illumination. 0 disables this feature",
        min=0, max=1024,
    )

    use_auto_tile: BoolProperty(
        name="Auto Tile",
        description="Deprecated, tiling is always enabled",
        default=True,
    )
    tile_size: IntProperty(
        name="Tile Size",
        default=2048,
        description="Render high resolution images in tiles of this size, to reduce memory usage. Tiles are cached to disk while rendering to save memory",
        min=8,
        max=8192,
    )

    # Various fine-tuning debug flags

    def _devices_update_callback(self, context):
        import _neural_render
        scene = context.scene.as_pointer()
        return _neural_render.debug_flags_update(scene)

    debug_use_cpu_avx2: BoolProperty(name="AVX2", default=True)
    debug_use_cpu_sse42: BoolProperty(name="SSE42", default=True)
    debug_bvh_layout: EnumProperty(
        name="BVH Layout",
        items=enum_bvh_layouts,
        default='EMBREE',
    )

    adaptive_compile_description = "Compile the Neural Render GPU kernel with only the feature set required for the current scene"

    debug_use_cuda_adaptive_compile: BoolProperty(
        name="Adaptive Compile",
        description=adaptive_compile_description,
        default=False)

    debug_use_optix_debug: BoolProperty(
        name="OptiX Module Debug",
        description="Load OptiX module in debug mode: lower logging verbosity level, enable validations, and lower optimization level",
        default=False)

    debug_use_hip_adaptive_compile: BoolProperty(
        name="Adaptive Compile",
        description=adaptive_compile_description,
        default=False)

    debug_use_metal_adaptive_compile: BoolProperty(
        name="Adaptive Compile",
        description=adaptive_compile_description,
        default=False)

    debug_use_texture_cache_eviction: BoolProperty(
        name="Cache Eviction",
        description="Evict unused tiles from the texture cache to free up memory",
        default=True)

    debug_texture_cache_preserve_unused: IntProperty(
        name="Preserve Unused MB",
        description="Preserve unused texture cache data, up to this amount of memory",
        min=0,
        default=0)

    @classmethod
    def register(cls):
        bpy.types.Scene.cycles = PointerProperty(
            name="Neural Render Render Settings",
            description="Neural Render render settings",
            type=cls,
        )

    @classmethod
    def unregister(cls):
        del bpy.types.Scene.cycles


class NeuralRenderCustomCameraSettings(bpy.types.PropertyGroup):
    __slots__ = ()

    @classmethod
    def register(cls):
        bpy.types.Camera.cycles_custom = PointerProperty(
            name="Neural Render Custom Camera Settings",
            description="Parameters for custom (OSL-based) cameras",
            type=cls,
        )

    @classmethod
    def unregister(cls):
        del bpy.types.Camera.cycles_custom


class NeuralRenderMaterialSettings(bpy.types.PropertyGroup):
    __slots__ = ()

    emission_sampling: EnumProperty(
        name="Emission Sampling",
        description="Sampling strategy for emissive surfaces",
        translation_context=i18n_contexts.id_light,
        items=enum_emission_sampling,
        default="AUTO",
    )

    use_bump_map_correction: BoolProperty(
        name="Bump Map Correction",
        description="Apply corrections to solve shadow terminator artifacts caused by bump mapping",
        default=True,
    )
    volume_sampling: EnumProperty(
        name="Volume Sampling",
        description="Sampling method to use for volumes",
        items=enum_volume_sampling,
        default='MULTIPLE_IMPORTANCE',
    )

    volume_interpolation: EnumProperty(
        name="Volume Interpolation",
        description="Interpolation method to use for smoke/fire volumes",
        items=enum_volume_interpolation,
        default='LINEAR',
    )

    volume_step_rate: FloatProperty(
        name="Step Rate",
        description="Scale the distance between volume shader samples when rendering the volume "
                    "(lower values give more accurate and detailed results, but also increased render time)",
        default=1.0,
        min=0.001, max=1000.0, soft_min=0.1, soft_max=10.0, precision=4
    )

    # Falcon Cycles-expansion: per-material Fast Caustics
    use_fast_caustics: BoolProperty(
        name="Fast Caustics",
        description="Fast analytic fake dispersion caustics through refractive/glass shadows for this material "
        "(works in both viewport and final render, GPU and CPU)",
        default=False,
    )
    fast_caustics_strength: FloatProperty(
        name="Strength",
        description="Brightness multiplier of Fast Caustics",
        min=0.0, soft_max=10.0, max=1000.0,
        default=1.5,
    )
    fast_caustics_shadow: FloatProperty(
        name="Shadow",
        description="Darkness of the glass object shadow outside the caustic lines (0 = bright, 1 = dark)",
        min=0.0, max=1.0,
        default=0.5,
    )
    fast_caustics_ior: FloatProperty(
        name="Caustics IOR",
        description="Independent refractive index used only for Fast Caustics (separate from surface BSDF IOR)",
        min=1.01, soft_max=4.0, max=10.0,
        default=1.45,
    )
    fast_caustics_dispersion: FloatProperty(
        name="Dispersion",
        description="Spectral wavelength dispersion amount for rainbow caustic bands",
        min=0.0, soft_max=3.0, max=20.0,
        default=0.5,
    )
    fast_caustics_focus: FloatProperty(
        name="Focus",
        description="Sharpness of the caustic lines and focal highlight",
        min=0.0, soft_max=6.0, max=50.0,
        default=1.2,
    )
    fast_caustics_folds: IntProperty(
        name="Folds",
        description="Number of folded caustic lines (1 = single crisp cusp line, 2-8 = multi-ring bands)",
        min=1, soft_max=4, max=8,
        default=2,
    )
    fast_caustics_ripple: FloatProperty(
        name="Ripple",
        description="Smooth procedural caustic wave/web modulation for water or textured glass",
        min=0.0, soft_max=3.0, max=20.0,
        default=0.0,
    )
    fast_caustics_focal_distance: FloatProperty(
        name="Focal Distance",
        description="Distance from the glass surface where convex-lens convergence peaks and smoothly inverts "
        "(0 disables the distance convex-lens boost)",
        min=0.0, soft_max=20.0, max=1000.0,
        default=0.8,
        unit='LENGTH',
    )
    fast_caustics_lens_power: FloatProperty(
        name="Convex Lens",
        description="Strength of the distance-based convex-lens Jacobian boost (0 = off, higher = stronger focus)",
        min=0.0, soft_max=5.0, max=50.0,
        default=1.0,
    )
    fast_caustics_lens_smooth: FloatProperty(
        name="Inversion Smooth",
        description="SDF-style smoothing width across the focal inversion boundary (smaller = sharper cusp, "
        "larger = softer liquid-like blend)",
        min=0.01, soft_max=1.0, max=10.0,
        default=0.15,
    )
    fast_caustics_reach: FloatProperty(
        name="Reach",
        description="Distance falloff scale for projected caustics (higher values carry light much farther, "
        "beyond physical attenuation)",
        min=0.05, soft_max=50.0, max=10000.0,
        default=2.5,
        unit='LENGTH',
    )

    @classmethod
    def register(cls):
        bpy.types.Material.cycles = PointerProperty(
            name="Neural Render Material Settings",
            description="Neural Render material settings",
            type=cls,
        )

    @classmethod
    def unregister(cls):
        del bpy.types.Material.cycles


# Falcon Cycles-expansion photometric light units (11-15 本人「ネットとかで使われやすい機能」→ LuxCore の
# 「物理的な光の単位(ルーメン・カンデラ)」): the value is converted to Blender's Power in watts, with
# Blender's convention of an ideal source of 683 lm/W, and written to light.energy (the C++ side reads
# only that). A spot light's power is the one of the point light its cone cuts.
LUMINOUS_EFFICACY = 683.0


def _light_unit_items(self, context):
    light = self.id_data
    if getattr(light, "type", None) == 'SUN':
        return (
            ('WATT', "Watts", "Strength in W/m² (Blender's own unit)", 0),
            ('LUX', "Lux", "Illuminance in lux (lm/m²)", 3),
        )
    return (
        ('WATT', "Watts", "Power in watts (Blender's own unit)", 0),
        ('LUMEN', "Lumens", "Luminous flux in lumens, as printed on a bulb's box", 1),
        ('CANDELA', "Candela", "Luminous intensity in candela, as in a lamp's data sheet "
         "(for an area light, straight in front of it)", 2),
    )


def light_watts_from_photometric(light, unit, value):
    if unit in {'LUMEN', 'LUX'}:
        return value / LUMINOUS_EFFICACY
    if unit == 'CANDELA':
        factor = math.pi if light.type == 'AREA' else 4.0 * math.pi
        return value * factor / LUMINOUS_EFFICACY
    return value


def _light_photometric_update(self, context):
    light = self.id_data
    if self.power_unit != 'WATT':
        light.energy = light_watts_from_photometric(light, self.power_unit, self.power_photometric)


def _light_unit_update(self, context):
    # Switching to a photometric unit starts from the current power, so the light does not jump.
    light = self.id_data
    if self.power_unit == 'WATT':
        return
    watts_per_unit = light_watts_from_photometric(light, self.power_unit, 1.0)
    if watts_per_unit > 0.0:
        self["power_photometric"] = light.energy / watts_per_unit


class NeuralRenderLightSettings(bpy.types.PropertyGroup):
    __slots__ = ()

    power_unit: EnumProperty(
        name="Unit",
        description="Unit to enter the light's strength in. Photometric units are converted to watts "
        "(683 lm/W)",
        items=_light_unit_items,
        update=_light_unit_update,
    )
    power_photometric: FloatProperty(
        name="Power",
        description="The light's strength in the chosen unit",
        min=0.0, soft_max=100000.0,
        default=1000.0,
        update=_light_photometric_update,
    )

    max_bounces: IntProperty(
        name="Max Bounces",
        description="Maximum number of bounces the light will contribute to the render",
        min=0, max=1024,
        default=1024,
    )
    use_multiple_importance_sampling: BoolProperty(
        name="Multiple Importance Sample",
        description="Use multiple importance sampling for the light, "
        "reduces noise for area lights and sharp glossy materials",
        default=True,
    )
    is_portal: BoolProperty(
        name="Is Portal",
        description="Use this area light to guide sampling of the background, "
        "note that this will make the light invisible",
        default=False,
    )
    is_caustics_light: BoolProperty(
        name="Shadow Caustics",
        description="Generate approximate caustics in shadows of refractive surfaces. "
        "Lights, caster and receiver objects must have shadow caustics options set to enable this",
        default=False,
    )

    @classmethod
    def register(cls):
        bpy.types.Light.cycles = PointerProperty(
            name="Neural Render Light Settings",
            description="Neural Render light settings",
            type=cls,
        )

    @classmethod
    def unregister(cls):
        del bpy.types.Light.cycles


class NeuralRenderWorldSettings(bpy.types.PropertyGroup):
    __slots__ = ()

    is_caustics_light: BoolProperty(
        name="Shadow Caustics",
        description="Generate approximate caustics in shadows of refractive surfaces. "
        "Lights, caster and receiver objects must have shadow caustics options set to enable this",
        default=False,
    )
    sampling_method: EnumProperty(
        name="Sampling Method",
        description="How to sample the background light",
        items=enum_world_mis,
        default='AUTOMATIC',
    )
    sample_map_resolution: IntProperty(
        name="Map Resolution",
        description="Importance map size is resolution x resolution/2; "
        "higher values potentially produce less noise, at the cost of memory and speed",
        min=4, max=8192,
        default=1024,
    )
    max_bounces: IntProperty(
        name="Max Bounces",
        description="Maximum number of bounces the background light will contribute to the render",
        min=0, max=1024,
        default=1024,
    )
    volume_sampling: EnumProperty(
        name="Volume Sampling",
        description="Sampling method to use for volumes",
        items=enum_volume_sampling,
        default='EQUIANGULAR',
    )
    volume_interpolation: EnumProperty(
        name="Volume Interpolation",
        description="Interpolation method to use for volumes",
        items=enum_volume_interpolation,
        default='LINEAR',
    )
    volume_step_size: FloatProperty(
        name="Step Size",
        description="Distance between volume shader samples when rendering the volume "
                    "(lower values give more accurate and detailed results, but also increased render time)",
        default=1.0,
        min=0.0000001, max=100000.0, soft_min=0.1, soft_max=100.0, precision=4
    )
    use_shadows: BoolProperty(
        name="Shadows",
        description="Enable shadow casting from the world",
        default=True,
    )

    @classmethod
    def register(cls):
        bpy.types.World.cycles = PointerProperty(
            name="Neural Render World Settings",
            description="Neural Render world settings",
            type=cls,
        )

    @classmethod
    def unregister(cls):
        del bpy.types.World.cycles


class NeuralRenderVisibilitySettings(bpy.types.PropertyGroup):
    __slots__ = ()

    camera: BoolProperty(
        name="Camera",
        description="World visibility for camera rays",
        default=True,
        update=update_world,
    )
    diffuse: BoolProperty(
        name="Diffuse",
        description="World visibility for diffuse reflection rays",
        default=True,
        update=update_world,
    )
    glossy: BoolProperty(
        name="Glossy",
        description="World visibility for glossy reflection rays",
        default=True,
        update=update_world,
    )
    transmission: BoolProperty(
        name="Transmission",
        description="World visibility for transmission rays",
        default=True,
        update=update_world,
    )
    shadow: BoolProperty(
        name="Shadow",
        description="World visibility for shadow rays",
        default=True,
        update=update_world,
    )
    scatter: BoolProperty(
        name="Volume Scatter",
        description="World visibility for volume scatter rays",
        default=True,
        update=update_world,
    )

    @classmethod
    def register(cls):
        bpy.types.World.cycles_visibility = PointerProperty(
            name="Neural Render Visibility Settings",
            description="Neural Render visibility settings",
            type=cls,
        )

    @classmethod
    def unregister(cls):
        del bpy.types.World.cycles_visibility


class NeuralRenderMeshSettings(bpy.types.PropertyGroup):
    __slots__ = ()

    @classmethod
    def register(cls):
        bpy.types.Mesh.cycles = PointerProperty(
            name="Neural Render Mesh Settings",
            description="Neural Render mesh settings",
            type=cls,
        )
        bpy.types.Curve.cycles = PointerProperty(
            name="Neural Render Mesh Settings",
            description="Neural Render mesh settings",
            type=cls,
        )
        bpy.types.MetaBall.cycles = PointerProperty(
            name="Neural Render Mesh Settings",
            description="Neural Render mesh settings",
            type=cls,
        )

    @classmethod
    def unregister(cls):
        del bpy.types.Mesh.cycles
        del bpy.types.Curve.cycles
        del bpy.types.MetaBall.cycles


class NeuralRenderObjectSettings(bpy.types.PropertyGroup):
    __slots__ = ()

    use_motion_blur: BoolProperty(
        name="Use Motion Blur",
        description="Use motion blur for this object",
        default=True,
    )

    use_deform_motion: BoolProperty(
        name="Use Deformation Motion",
        description="Use deformation motion blur for this object",
        default=True,
    )

    motion_steps: IntProperty(
        name="Motion Steps",
        description="Control accuracy of motion blur, more steps gives more memory usage (actual number of steps is 2^(steps - 1))",
        min=1,
        max=7,
        default=1,
    )

    use_camera_cull: BoolProperty(
        name="Use Camera Cull",
        description="Allow this object and its duplicators to be culled by camera space culling",
        default=False,
    )

    use_distance_cull: BoolProperty(
        name="Use Distance Cull",
        description="Allow this object and its duplicators to be culled by distance from camera",
        default=False,
    )

    shadow_terminator_offset: FloatProperty(
        name="Shadow Terminator Shading Offset",
        description="Push the shadow terminator towards the light to hide artifacts on low poly geometry",
        min=0.0, max=1.0,
        default=0.0,
    )

    shadow_terminator_geometry_offset: FloatProperty(
        name="Shadow Terminator Geometry Offset",
        description="Offset rays from the surface to reduce shadow terminator artifact on low poly geometry. Only affects triangles at grazing angles to light",
        min=0.0,
        max=1.0,
        default=0.1,
    )

    ao_distance: FloatProperty(
        name="AO Distance",
        description="AO distance used for approximate global illumination (0 means use world setting)",
        min=0.0,
        default=0.0,
        subtype='DISTANCE',
    )

    is_caustics_caster: BoolProperty(
        name="Cast Shadow Caustics",
        description="With refractive materials, generate approximate caustics in shadows of this object. "
        "Up to 10 bounces inside this object are taken into account. Lights, caster and receiver objects "
        "must have shadow caustics options set to enable this",
        default=False,
    )

    is_caustics_receiver: BoolProperty(
        name="Receive Shadow Caustics",
        description="Receive approximate caustics from refractive materials in shadows on this object. "
        "Lights, caster and receiver objects must have shadow caustics options set to enable this",
        default=False,
    )

    @classmethod
    def register(cls):
        bpy.types.Object.cycles = PointerProperty(
            name="Neural Render Object Settings",
            description="Neural Render object settings",
            type=cls,
        )

    @classmethod
    def unregister(cls):
        del bpy.types.Object.cycles


class NeuralRenderCurveRenderSettings(bpy.types.PropertyGroup):
    __slots__ = ()

    shape: EnumProperty(
        name="Shape",
        description="Form of curves",
        items=enum_curve_shape,
        default='RIBBONS',
    )
    subdivisions: IntProperty(
        name="Subdivisions",
        description="Number of subdivisions used in Cardinal curve intersection (power of 2)",
        min=0, max=24,
        default=2,
    )

    @classmethod
    def register(cls):
        bpy.types.Scene.cycles_curves = PointerProperty(
            name="Neural Render Curves Rendering Settings",
            description="Neural Render curves rendering settings",
            type=cls,
        )

    @classmethod
    def unregister(cls):
        del bpy.types.Scene.cycles_curves


class NeuralRenderRenderLayerSettings(bpy.types.PropertyGroup):
    __slots__ = ()

    pass_debug_sample_count: BoolProperty(
        name="Debug Sample Count",
        description="Number of samples per pixel taken, divided by the maximum number of samples. To analyze adaptive sampling",
        default=False,
        update=update_render_passes,
    )
    pass_render_time: BoolProperty(
        name="Render Time",
        description="Reports time per pixel in milliseconds. Supported only on CPU render devices",
        default=False,
        update=update_render_passes,
    )
    use_pass_volume_direct: BoolProperty(
        name="Volume Direct",
        description="Deliver direct volumetric scattering pass",
        default=False,
        update=update_render_passes,
    )
    use_pass_volume_indirect: BoolProperty(
        name="Volume Indirect",
        description="Deliver indirect volumetric scattering pass",
        default=False,
        update=update_render_passes,
    )
    use_pass_volume_scatter: BoolProperty(
        name="Volume Scatter",
        description="Contribution of paths that scattered in the volume at the primary ray",
        default=False,
        update=update_render_passes,
    )
    use_pass_volume_transmit: BoolProperty(
        name="Volume Transmit",
        description="Contribution of paths that transmitted through the volume at the primary ray",
        default=False,
        update=update_render_passes,
    )
    use_pass_volume_majorant: BoolProperty(
        name="Volume Majorant",
        description="Majorant transmittance of the volume",
        default=False,
        update=update_render_passes,
    )

    use_pass_shadow_catcher: BoolProperty(
        name="Shadow Catcher",
        description="Pass containing shadows and light which is to be multiplied into backdrop",
        default=False,
        update=update_render_passes,
    )

    use_denoising: BoolProperty(
        name="Use Denoising",
        description="Denoise the rendered image",
        default=True,
        update=update_render_passes,
    )
    denoising_store_passes: BoolProperty(
        name="Store Denoising Passes",
        description="Store the denoising feature passes and the noisy image. The passes adapt to the denoiser selected for rendering",
        default=False,
        update=update_render_passes,
    )
    denoising_store_motion_passes: BoolProperty(
        name="Store Denoising Motion Passes",
        description="Store the denoising motion passes, for temporal denoisers",
        default=False,
        update=update_render_passes,
    )
    denoising_pass_follow_reflections: BoolProperty(
        name="Denoising Pass Reflections",
        description="Follow reflections for the denoising feature passes",
        default=True,
        update=update_render_passes,
    )
    denoising_pass_use_albedo_roughness_weighting: BoolProperty(
        name="Denoising Pass Albedo Roughness Weighting",
        description="Use roughness-based weighting of the albedo for the denoising feature passes",
        default=True,
        update=update_render_passes,
    )

    @classmethod
    def register(cls):
        bpy.types.ViewLayer.cycles = PointerProperty(
            name="Neural Render ViewLayer Settings",
            description="Neural Render ViewLayer Settings",
            type=cls,
        )

    @classmethod
    def unregister(cls):
        del bpy.types.ViewLayer.cycles


class NeuralRenderDeviceSettings(bpy.types.PropertyGroup):
    # Runtime properties
    __slots__ = ("is_optimized", "meets_driver_requirement")

    # Properties saved in preferences
    id: StringProperty(name="ID", description="Unique identifier of the device")
    name: StringProperty(name="Name", description="Name of the device")
    use: BoolProperty(name="Use", description="Use device for rendering", default=True)
    type: EnumProperty(name="Type", items=enum_device_type, default='CUDA')


# Falcon: the DLSS runtime folder chosen in Preferences > Falcon. The denoiser reads the folders from
# FALCON_DLSS_RUNTIME_PATH (integrator/denoiser_dlss.cpp), so the setting is put in front of what the
# environment had when Blender started (e.g. the folder given by a launcher), which stays as a fallback.
_DLSS_RUNTIME_ENV = "FALCON_DLSS_RUNTIME_PATH"
_dlss_runtime_env_at_start = None


def falcon_dlss_runtime_apply(prefs):
    import os
    global _dlss_runtime_env_at_start
    if _dlss_runtime_env_at_start is None:
        _dlss_runtime_env_at_start = os.environ.get(_DLSS_RUNTIME_ENV, "")
    folders = []
    chosen = bpy.path.abspath(prefs.dlss_runtime_path).strip() if prefs is not None else ""
    if chosen:
        folders.append(os.path.normpath(chosen))
    for folder in _dlss_runtime_env_at_start.split(os.pathsep):
        # The same folder only once (the launcher may already name the chosen one).
        if folder and os.path.normpath(folder) not in folders:
            folders.append(os.path.normpath(folder))
    if folders:
        os.environ[_DLSS_RUNTIME_ENV] = os.pathsep.join(folders)
    elif _DLSS_RUNTIME_ENV in os.environ:
        del os.environ[_DLSS_RUNTIME_ENV]


def falcon_dlss_runtime_files(folder):
    """The DLSS Ray Reconstruction runtime files in a folder (empty when there are none)."""
    import os
    import sys
    if not folder or not os.path.isdir(folder):
        return []
    if sys.platform == "win32":
        return sorted(f for f in os.listdir(folder) if f.lower().startswith("nvngx_dlssd") and f.lower().endswith(".dll"))
    return sorted(f for f in os.listdir(folder) if f.startswith("libnvidia-ngx-dlssd.so"))


def _dlss_runtime_path_update(self, _context):
    falcon_dlss_runtime_apply(self)


class NeuralRenderPreferences(bpy.types.AddonPreferences):
    bl_idname = __package__

    dlss_runtime_path: StringProperty(
        name="DLSS Runtime Folder",
        description="Folder holding the DLSS Ray Reconstruction runtime (libnvidia-ngx-dlssd.so.* on Linux, "
                    "nvngx_dlssd.dll on Windows). It is searched before the NVIDIA driver. "
                    "Restart Blender after changing it",
        subtype='DIR_PATH',
        default="",
        update=_dlss_runtime_path_update,
    )

    @staticmethod
    def default_device():
        import platform
        # Default to selecting the Metal compute device on Apple Silicon GPUs
        # (drivers are tightly integrated with macOS so pose no stability risk)
        if (platform.system() == 'Darwin') and (platform.machine() == 'arm64'):
            return 5
        return 0

    def get_device_types(self, context):
        import _neural_render
        has_cuda, has_optix, has_hip, has_metal, has_oneapi, has_hiprt = _neural_render.get_device_types()

        list = [('NONE', "None", n_("Do not use compute device"), 0)]
        if has_cuda:
            list.append(('CUDA', "CUDA", n_("Use CUDA for GPU acceleration"), 1))
        if has_optix:
            list.append(('OPTIX', "OptiX", n_("Use OptiX for GPU acceleration"), 3))
        if has_hip:
            list.append(('HIP', "HIP", n_("Use HIP for GPU acceleration"), 4))
        if has_metal:
            list.append(('METAL', "Metal", n_("Use Metal for GPU acceleration"), 5))
        if has_oneapi:
            list.append(('ONEAPI', "oneAPI", n_("Use oneAPI for GPU acceleration"), 6))

        return list

    compute_device_type: EnumProperty(
        name="Compute Device Type",
        description="Device to use for computation (rendering with Neural Render)",
        default=NeuralRenderPreferences.default_device(),
        items=NeuralRenderPreferences.get_device_types,
    )

    devices: CollectionProperty(type=NeuralRenderDeviceSettings)

    peer_memory: BoolProperty(
        name="Distribute memory across devices",
        description="Make more room for large scenes to fit by distributing memory across interconnected devices (e.g. via NVLink) rather than duplicating it",
        default=False,
    )

    metalrt: EnumProperty(
        name="MetalRT",
        description="MetalRT for ray tracing uses less memory for scenes which use curves extensively, and can give better "
                    "performance in specific cases",
        default='AUTO',
        items=(
            ('OFF', "Off", "Disable MetalRT (uses BVH2 layout for intersection queries)"),
            ('ON', "On", "Enable MetalRT for intersection queries"),
            ('AUTO', "Auto", "Automatically pick the fastest intersection method"),
        ),
    )

    use_hiprt: BoolProperty(
        name="HIP RT",
        description="HIP RT enables AMD hardware ray tracing on RDNA2 and above",
        default=True,
    )

    use_oneapirt: BoolProperty(
        name="Embree on GPU",
        description="Embree on GPU enables the use of hardware ray tracing on Intel GPUs, providing better overall performance",
        default=True,
    )

    kernel_optimization_level: EnumProperty(
        name="Kernel Optimization",
        description="Kernels can be optimized based on scene content. Optimized kernels are requested at the start of a render. "
                    "If optimized kernels are not available, rendering will proceed using generic kernels until the optimized set "
                    "is available in the cache. This can result in additional CPU usage for a brief time (tens of seconds)",
        default='FULL',
        items=(
            ('OFF', "Off", "Disable kernel optimization. Slowest rendering, no extra background CPU usage"),
            ('INTERSECT', "Intersection only", "Optimize only intersection kernels. Faster rendering, negligible extra background CPU usage"),
            ('FULL', "Full", "Optimize all kernels. Fastest rendering, may result in extra background CPU usage"),
        ),
    )

    # Be careful when deciding when to call this function,
    # as Blender can crash with `_neural_render.available_devices()` on some drivers.
    def get_device_list(self, compute_device_type):
        import _neural_render
        device_list = _neural_render.available_devices(compute_device_type)
        # Make sure device entries are up to date and not referenced before
        # we know we won't add new devices. This way we guarantee to not
        # hold pointers to a resized array.
        self.update_device_entries(device_list)
        return device_list

    def find_existing_device_entry(self, device):
        for device_entry in self.devices:
            if device_entry.id == device[2] and device_entry.type == device[1]:
                return device_entry
        return None

    def update_device_entries(self, device_list):
        for device in device_list:
            if not device[1] in {'CUDA', 'OPTIX', 'CPU', 'HIP', 'METAL', 'ONEAPI'}:
                continue
            # Try to find existing Device entry
            entry = self.find_existing_device_entry(device)
            if not entry:
                # Create new entry if no existing one was found
                entry = self.devices.add()
                entry.id = device[2]
                entry.name = device[0]
                entry.type = device[1]
                entry.use = entry.type != 'CPU'
            elif entry.name != device[0]:
                # Update name in case it changed
                entry.name = device[0]

    # Gets all devices types to display in the preferences for a compute device type.
    # This includes the CPU device.
    def get_devices_for_type(self, compute_device_type, device_list=None):
        # Layout of the device tuples: (Name, Type, Persistent ID)
        if device_list is None:
            device_list = self.get_device_list(compute_device_type)

        # Sort entries into lists
        devices = []
        cpu_devices = []
        for device in device_list:
            entry = self.find_existing_device_entry(device)
            entry.is_optimized = device[7]
            entry.meets_driver_requirement = device[8]
            if entry.type == compute_device_type:
                devices.append(entry)
            elif entry.type == 'CPU':
                cpu_devices.append(entry)
        # Extend all GPU devices with CPU.
        if len(devices) and compute_device_type != 'CPU':
            devices.extend(cpu_devices)
        return devices

    # Refresh device list. This does not happen automatically on Blender
    # startup due to unstable drivers that can cause crashes.
    def refresh_devices(self):
        # Ensure `self.devices` is not re-allocated when the second call to
        # get_devices_for_type is made, freeing items from the first list.
        for device_type in ('CUDA', 'OPTIX', 'HIP', 'METAL', 'ONEAPI'):
            # Query the device list to trigger all required updates.
            # Note that even though the device list is unused,
            # the function has side-effects with internal state updates.
            _device_list = self.get_device_list(device_type)

    # Deprecated: use refresh_devices instead.
    def get_devices(self, compute_device_type=''):
        self.refresh_devices()
        return None

    def get_compute_device_type(self):
        if self.compute_device_type == '':
            return 'NONE'
        return self.compute_device_type

    def get_num_gpu_devices(self):
        compute_device_type = self.get_compute_device_type()

        num = 0
        if compute_device_type != 'NONE':
            for device in self.get_device_list(compute_device_type):
                if device[1] != compute_device_type:
                    continue

                # Skip devices that do not meet the driver requirement.
                if not device[8]:
                    continue

                for dev in self.devices:
                    if dev.use and dev.id == device[2]:
                        num += 1
        return num

    def has_multi_device(self):
        compute_device_type = self.get_compute_device_type()
        if compute_device_type != 'NONE':
            for device in self.get_device_list(compute_device_type):
                if device[1] == compute_device_type:
                    continue

                # Skip devices that do not meet the driver requirement.
                if not device[8]:
                    continue

                for dev in self.devices:
                    if dev.use and dev.id == device[2]:
                        return True

        return False

    def has_active_device(self):
        return self.get_num_gpu_devices() > 0

    def has_oidn_gpu_devices(self):
        compute_device_type = self.get_compute_device_type()

        # We need non-CPU devices, used for rendering and supporting OIDN GPU denoising
        if compute_device_type != 'NONE':
            for device in self.get_device_list(compute_device_type):
                device_type = device[1]
                if device_type == 'CPU':
                    continue

                # Skip devices that do not meet the driver requirement.
                if not device[8]:
                    continue

                has_device_oidn_support = device[5]
                if has_device_oidn_support and self.find_existing_device_entry(device).use:
                    return True

        return False

    def has_dlss_gpu_devices(self):
        compute_device_type = self.get_compute_device_type()

        # We need non-CPU devices, used for rendering and supporting DLSS
        if compute_device_type != 'NONE':
            for device in self.get_device_list(compute_device_type):
                device_type = device[1]
                if device_type == 'CPU':
                    continue

                # Skip devices that do not meet the driver requirement.
                if not device[8]:
                    continue

                has_device_dlss_support = device[9]
                if has_device_dlss_support and self.find_existing_device_entry(device).use:
                    return True

        return False

    def has_optixdenoiser_gpu_devices(self):
        compute_device_type = self.get_compute_device_type()

        if compute_device_type == 'OPTIX':
            # We need any OptiX devices, used for rendering
            for device in self.get_device_list(compute_device_type):
                device_type = device[1]
                if device_type == 'CPU':
                    continue

                # Skip devices that do not meet the driver requirement.
                if not device[8]:
                    continue

                has_device_optixdenoiser_support = device[6]
                if has_device_optixdenoiser_support and self.find_existing_device_entry(device).use:
                    return True

        return False

    @staticmethod
    def _format_device_name(name):
        import unicodedata
        return name.replace('(TM)', unicodedata.lookup('TRADE MARK SIGN')) \
                   .replace('(tm)', unicodedata.lookup('TRADE MARK SIGN')) \
                   .replace('(R)', unicodedata.lookup('REGISTERED SIGN')) \
                   .replace('(C)', unicodedata.lookup('COPYRIGHT SIGN'))

    def _draw_devices(self, layout, device_type, device_list):
        box = layout.box()

        # Get preference devices, including CPU.
        devices = self.get_devices_for_type(device_type, device_list)

        found_device = False
        for device in devices:
            if device.type == device_type:
                found_device = True
                break

        optix_minimum_driver_version = "580"
        cuda_minimum_driver_version = "580"
        hip_minimum_adrenalin_driver_version = "24.9.1"
        hip_minimum_pro_driver_version = "24.Q4"
        hip_minimum_linux_driver_version = "24.30"
        hip_rocm_minimum_version = "6.3"
        oneapi_minimum_windows_driver_version = "XX.X.101.8306"
        oneapi_minimum_linux_driver_version = "XX.XX.37435.3"

        if not found_device:
            col = box.column(align=True)
            col.label(text=rpt_("No compatible GPUs found for Neural Render"), icon='STATUS_INFO', translate=False)

            if device_type == 'CUDA':
                compute_capability = "5.0"
                col.label(text=rpt_("Requires NVIDIA GPU with compute capability %s") % compute_capability,
                          icon='BLANK1', translate=False)
                col.label(text=rpt_("and NVIDIA driver version %s or newer") % cuda_minimum_driver_version,
                          icon='BLANK1', translate=False)
            elif device_type == 'OPTIX':
                compute_capability = "5.0"
                col.label(text=rpt_("Requires NVIDIA GPU with compute capability %s") % compute_capability,
                          icon='BLANK1', translate=False)
                col.label(text=rpt_("and NVIDIA driver version %s or newer") % optix_minimum_driver_version,
                          icon='BLANK1', translate=False)
            elif device_type == 'HIP':
                import sys
                if sys.platform[:3] == "win":
                    col.label(
                        text=rpt_("Requires AMD GPU with RDNA architecture"),
                        icon='BLANK1',
                        translate=False)
                    col.label(text=rpt_("and AMD Adrenalin driver %s or newer") %
                              hip_minimum_adrenalin_driver_version, icon='BLANK1', translate=False)
                    col.label(text=rpt_("or AMD Radeon Pro %s driver or newer") %
                              hip_minimum_pro_driver_version, icon='BLANK1', translate=False)
                elif sys.platform.startswith("linux"):
                    col.label(
                        text=rpt_("Requires AMD GPU with RDNA architecture"),
                        icon='BLANK1',
                        translate=False)
                    col.label(
                        text=rpt_("and ROCm HIP Runtime %s or newer") %
                        hip_rocm_minimum_version, icon='BLANK1', translate=False)
                    col.label(text=rpt_("or AMD driver version %s or newer") %
                              hip_minimum_linux_driver_version, icon='BLANK1', translate=False)
            elif device_type == 'ONEAPI':
                import sys
                if sys.platform.startswith("win"):
                    # NOTE(@sirgienko)
                    # We need NEO driver version 35716 or higher, see oneapi/device_impl.cpp for more details.
                    # The minimal version for Intel® Arc™ GPUs is driver 101.8331
                    # The minimal version for Intel® Arc™ Pro GPUs is driver 101.8306
                    # The previous driver version for Intel® Arc™ GPUs, before 101.8331, was driver 101.8250
                    # and no intermediate versions were publicly available between 8250 and 8331 for Intel® Arc™ GPUs.
                    # As a result, we can safely recommend users to use driver version 8306 or higher, without needing
                    # to distinguish between Intel® Arc™ and Intel® Arc™ Pro users.
                    col.label(
                        text=self._format_device_name(
                            rpt_("Requires Intel(R) Arc(TM) GPUs or newer Intel(R) Graphics")),
                        icon='BLANK1',
                        translate=False)
                    col.label(text=rpt_("with Windows driver version %s or newer") %
                              oneapi_minimum_windows_driver_version, icon='BLANK1', translate=False)
                elif sys.platform.startswith("linux"):
                    col.label(
                        text=self._format_device_name(
                            rpt_("Requires Intel(R) Arc(TM) GPUs or newer Intel(R) Graphics")),
                        icon='BLANK1',
                        translate=False)
                    col.label(
                        text=rpt_("  - intel-level-zero-gpu or intel-compute-runtime version"),
                        icon='BLANK1',
                        translate=False)
                    col.label(
                        text=rpt_("    %s or newer") %
                        oneapi_minimum_linux_driver_version,
                        icon='BLANK1',
                        translate=False)
                    col.label(text=rpt_("  - oneAPI Level-Zero Loader"), icon='BLANK1', translate=False)
            elif device_type == 'METAL':
                mac_version = "13.0"
                col.label(text=rpt_("Requires Apple Silicon with macOS %s or newer") % mac_version,
                          icon='BLANK1', translate=False)
            return

        has_usable_gpu_device = False
        for device in devices:
            name = self._format_device_name(device.name)
            if not device.is_optimized:
                name += rpt_(" (Unoptimized Performance)")

            col = box.column()
            row = col.row()

            if not device.meets_driver_requirement:
                import sys
                row.active = False
                name += rpt_(" (Disabled)")
                row.prop(device, "use", text=name, translate=False)

                details = ""
                if device.type == 'CUDA':
                    details = rpt_("Requires NVIDIA driver version %s or newer") % cuda_minimum_driver_version
                elif device.type == 'OPTIX':
                    details = rpt_("Requires NVIDIA driver version %s or newer") % optix_minimum_driver_version
                elif device.type == 'HIP':
                    if sys.platform[:3] == "win":
                        details = rpt_("Requires AMD Adrenalin driver %s or newer, or AMD Radeon Pro %s driver or newer") % (
                            hip_minimum_adrenalin_driver_version, hip_minimum_pro_driver_version)
                    elif sys.platform.startswith("linux"):
                        details = rpt_("Requires ROCm HIP Runtime %s or newer, or AMD driver version %s or newer") % (
                            hip_rocm_minimum_version, hip_minimum_linux_driver_version)
                elif device.type == 'ONEAPI':
                    if sys.platform.startswith("win"):
                        details = rpt_(
                            "Requires Windows driver version %s or newer") % oneapi_minimum_windows_driver_version
                    elif sys.platform.startswith("linux"):
                        details = rpt_(
                            "Requires intel-level-zero-gpu or intel-compute-runtime version %s or newer") % oneapi_minimum_linux_driver_version

                if not details:
                    details = rpt_("Driver upgrade required")

                sub = col.row()
                sub.active = False
                sub.label(icon='BLANK1', text=details, translate=False)
            else:
                if device.type != 'CPU':
                    if device.use:
                        has_usable_gpu_device = True
                else:
                    # CPU is always listed last (by convention in get_devices()),
                    # see get_devices_for_type implementation.
                    # Grey it out if no GPU device is enabled, because CPU here
                    # is meant as a supplement to GPU rendering. For CPU-only
                    # rendering, select the "None" compute device type instead.
                    if not has_usable_gpu_device:
                        row.active = False
                row.prop(device, "use", text=name, translate=False)

    def draw_impl(self, layout, context):
        row = layout.row()
        row.prop(self, "compute_device_type", expand=True)

        compute_device_type = self.get_compute_device_type()
        if compute_device_type == 'NONE':
            return
        row = layout.row()
        devices = self.get_device_list(compute_device_type)
        self._draw_devices(row, compute_device_type, devices)

        import _neural_render
        has_peer_memory = False
        has_enabled_hardware_rt = False
        has_disabled_hardware_rt = False
        for device in devices:
            if not self.find_existing_device_entry(device).use:
                continue
            if device[1] != compute_device_type:
                continue

            # device[8] == DeviceInfo.meets_driver_requirement
            # For more details see available_devices_func function in python.cpp
            if not device[8]:
                # Devices that do not meet the driver requirement are not used;
                # skip them.
                continue

            # device[3] == DeviceInfo.has_peer_memory
            if device[3]:
                has_peer_memory = True

            # device[4] == DeviceInfo.use_hardware_raytracing
            if device[4]:
                has_enabled_hardware_rt = True
            else:
                has_disabled_hardware_rt = True

        # Any device without RT support will disable it for all.
        has_hardware_rt = has_enabled_hardware_rt and not has_disabled_hardware_rt

        if has_peer_memory:
            row = layout.row()
            row.use_property_split = True
            row.prop(self, "peer_memory")

        if compute_device_type == 'METAL':
            import platform

            # MetalRT only works on Apple Silicon.
            if (platform.machine() == 'arm64'):
                col = layout.column()
                col.use_property_split = True
                col.prop(self, "kernel_optimization_level")
                row = col.row()
                row.active = has_hardware_rt
                row.prop(self, "metalrt")

        if compute_device_type == 'HIP':
            row = layout.row()
            row.active = has_hardware_rt
            row.prop(self, "use_hiprt")

        elif compute_device_type == 'ONEAPI' and _neural_render.with_embree_gpu:
            row = layout.row()
            row.active = has_hardware_rt
            row.prop(self, "use_oneapirt")

    def draw(self, context):
        self.draw_impl(self.layout, context)


class NeuralRenderView3DShadingSettings(bpy.types.PropertyGroup):
    __slots__ = ()

    prefs = bpy.context.preferences
    use_debug = prefs.experimental.use_cycles_debug and prefs.view.show_developer_ui

    render_pass: EnumProperty(
        name="Render Pass",
        description="Render pass to show in the 3D Viewport",
        items=enum_view3d_shading_render_pass +
        enum_view3d_debug_render_pass if use_debug else enum_view3d_shading_render_pass,
        default='COMBINED',
    )
    show_active_pixels: BoolProperty(
        name="Show Active Pixels",
        description="When using adaptive sampling highlight pixels which are being sampled",
    )


def register():
    bpy.utils.register_class(NeuralRenderLightMixerItem)
    bpy.utils.register_class(NeuralRenderRenderSettings)
    bpy.utils.register_class(NeuralRenderCustomCameraSettings)
    bpy.utils.register_class(NeuralRenderMaterialSettings)
    bpy.utils.register_class(NeuralRenderLightSettings)
    bpy.utils.register_class(NeuralRenderWorldSettings)
    bpy.utils.register_class(NeuralRenderVisibilitySettings)
    bpy.utils.register_class(NeuralRenderMeshSettings)
    bpy.utils.register_class(NeuralRenderObjectSettings)
    bpy.utils.register_class(NeuralRenderCurveRenderSettings)
    bpy.utils.register_class(NeuralRenderDeviceSettings)
    bpy.utils.register_class(NeuralRenderPreferences)
    bpy.utils.register_class(NeuralRenderRenderLayerSettings)
    bpy.utils.register_class(NeuralRenderView3DShadingSettings)

    bpy.types.View3DShading.cycles = bpy.props.PointerProperty(
        name="Neural Render Settings",
        type=NeuralRenderView3DShadingSettings,
    )


def unregister():
    bpy.utils.unregister_class(NeuralRenderRenderSettings)
    bpy.utils.unregister_class(NeuralRenderCustomCameraSettings)
    bpy.utils.unregister_class(NeuralRenderMaterialSettings)
    bpy.utils.unregister_class(NeuralRenderLightSettings)
    bpy.utils.unregister_class(NeuralRenderWorldSettings)
    bpy.utils.unregister_class(NeuralRenderMeshSettings)
    bpy.utils.unregister_class(NeuralRenderObjectSettings)
    bpy.utils.unregister_class(NeuralRenderVisibilitySettings)
    bpy.utils.unregister_class(NeuralRenderCurveRenderSettings)
    bpy.utils.unregister_class(NeuralRenderDeviceSettings)
    bpy.utils.unregister_class(NeuralRenderPreferences)
    bpy.utils.unregister_class(NeuralRenderRenderLayerSettings)
    bpy.utils.unregister_class(NeuralRenderView3DShadingSettings)
    bpy.utils.unregister_class(NeuralRenderLightMixerItem)
