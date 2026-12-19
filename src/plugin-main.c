// Beauty Camera Filter - plugin OBS buatan sendiri (tanpa dependensi plugin lain)
// Filter video: denoise, beauty (haluskan kulit), cerah, hangat, tajam, blur background.
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>

OBS_DECLARE_MODULE()

#define FILTER_ID "beauty_camera_filter"

enum { MODE_OFF = 0, MODE_OVAL = 1, MODE_CAPTURE = 2 };

struct bc_filter {
	obs_source_t *ctx;
	gs_effect_t *effect;
	gs_texrender_t *bg_tex;
	bool bg_valid;
	bool capture_next;

	float denoise, beauty, bright, warm, sharpen;
	float blur;
	int mode;
	float oval_x, oval_y, oval_w, oval_h, feather;
	float thresh;

	gs_eparam_t *p_image, *p_bg, *p_px, *p_aspect, *p_denoise, *p_beauty, *p_bright, *p_warm, *p_sharpen,
		*p_blur, *p_mode, *p_oval, *p_feather, *p_thresh, *p_bgok;
};

static const char *bc_get_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return "Beauty Camera (Denoise + Beauty + Blur BG)";
}

static void bc_update(void *data, obs_data_t *s)
{
	struct bc_filter *f = data;
	f->denoise = (float)obs_data_get_double(s, "denoise") / 100.0f;
	f->beauty = (float)obs_data_get_double(s, "beauty") / 100.0f;
	f->bright = (float)obs_data_get_double(s, "bright") / 100.0f;
	f->warm = (float)obs_data_get_double(s, "warm") / 100.0f;
	f->sharpen = (float)obs_data_get_double(s, "sharpen") / 100.0f;
	f->blur = (float)obs_data_get_double(s, "blur");
	f->mode = (int)obs_data_get_int(s, "mode");
	f->oval_x = (float)obs_data_get_double(s, "oval_x") / 100.0f;
	f->oval_y = (float)obs_data_get_double(s, "oval_y") / 100.0f;
	f->oval_w = (float)obs_data_get_double(s, "oval_w") / 100.0f;
	f->oval_h = (float)obs_data_get_double(s, "oval_h") / 100.0f;
	f->feather = (float)obs_data_get_double(s, "feather") / 100.0f;
	f->thresh = (float)obs_data_get_double(s, "thresh") / 100.0f;
}

static void *bc_create(obs_data_t *settings, obs_source_t *source)
{
	struct bc_filter *f = bzalloc(sizeof(*f));
	f->ctx = source;

	char *path = obs_module_file("beauty.effect");
	obs_enter_graphics();
	f->effect = gs_effect_create_from_file(path, NULL);
	if (f->effect) {
		f->p_image = gs_effect_get_param_by_name(f->effect, "image");
		f->p_bg = gs_effect_get_param_by_name(f->effect, "bg_image");
		f->p_px = gs_effect_get_param_by_name(f->effect, "px");
		f->p_aspect = gs_effect_get_param_by_name(f->effect, "aspect");
		f->p_denoise = gs_effect_get_param_by_name(f->effect, "denoise");
		f->p_beauty = gs_effect_get_param_by_name(f->effect, "beauty");
		f->p_bright = gs_effect_get_param_by_name(f->effect, "bright");
		f->p_warm = gs_effect_get_param_by_name(f->effect, "warm");
		f->p_sharpen = gs_effect_get_param_by_name(f->effect, "sharpen");
		f->p_blur = gs_effect_get_param_by_name(f->effect, "blur_px");
		f->p_mode = gs_effect_get_param_by_name(f->effect, "mode");
		f->p_oval = gs_effect_get_param_by_name(f->effect, "oval");
		f->p_feather = gs_effect_get_param_by_name(f->effect, "feather");
		f->p_thresh = gs_effect_get_param_by_name(f->effect, "bg_thresh");
		f->p_bgok = gs_effect_get_param_by_name(f->effect, "bg_ok");
	}
	f->bg_tex = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	if (!f->effect)
		blog(LOG_ERROR, "[beauty-camera] gagal memuat beauty.effect dari %s", path ? path : "(null)");
	bfree(path);

	bc_update(f, settings);
	return f;
}

static void bc_destroy(void *data)
{
	struct bc_filter *f = data;
	obs_enter_graphics();
	if (f->effect)
		gs_effect_destroy(f->effect);
	if (f->bg_tex)
		gs_texrender_destroy(f->bg_tex);
	obs_leave_graphics();
	bfree(f);
}

static void bc_defaults(obs_data_t *s)
{
	obs_data_set_default_double(s, "denoise", 60.0);
	obs_data_set_default_double(s, "beauty", 50.0);
	obs_data_set_default_double(s, "bright", 20.0);
	obs_data_set_default_double(s, "warm", 10.0);
	obs_data_set_default_double(s, "sharpen", 15.0);
	obs_data_set_default_double(s, "blur", 18.0);
	obs_data_set_default_int(s, "mode", MODE_OVAL);
	obs_data_set_default_double(s, "oval_x", 50.0);
	obs_data_set_default_double(s, "oval_y", 52.0);
	obs_data_set_default_double(s, "oval_w", 32.0);
	obs_data_set_default_double(s, "oval_h", 50.0);
	obs_data_set_default_double(s, "feather", 35.0);
	obs_data_set_default_double(s, "thresh", 12.0);
}

static bool bc_capture_clicked(obs_properties_t *props, obs_property_t *prop, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(prop);
	struct bc_filter *f = data;
	f->capture_next = true;
	return false;
}

static obs_properties_t *bc_properties(void *data)
{
	obs_properties_t *p = obs_properties_create();
	obs_properties_add_float_slider(p, "denoise", "Denoise (hilangkan bintik noise)", 0, 100, 1);
	obs_properties_add_float_slider(p, "beauty", "Beauty (haluskan kulit)", 0, 100, 1);
	obs_properties_add_float_slider(p, "bright", "Cerah", 0, 100, 1);
	obs_properties_add_float_slider(p, "warm", "Hangat", 0, 100, 1);
	obs_properties_add_float_slider(p, "sharpen", "Tajam", 0, 100, 1);

	obs_property_t *m = obs_properties_add_list(p, "mode", "Blur background", OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(m, "Mati", MODE_OFF);
	obs_property_list_add_int(m, "Mode Oval (fokus tengah)", MODE_OVAL);
	obs_property_list_add_int(m, "Mode Capture Background (kamera diam)", MODE_CAPTURE);
	obs_properties_add_float_slider(p, "blur", "Kekuatan blur (px)", 0, 60, 1);
	obs_properties_add_float_slider(p, "feather", "Kehalusan tepi", 0, 100, 1);

	obs_properties_add_float_slider(p, "oval_x", "Oval: posisi X", 0, 100, 1);
	obs_properties_add_float_slider(p, "oval_y", "Oval: posisi Y", 0, 100, 1);
	obs_properties_add_float_slider(p, "oval_w", "Oval: lebar", 5, 100, 1);
	obs_properties_add_float_slider(p, "oval_h", "Oval: tinggi", 5, 100, 1);

	obs_properties_add_button2(p, "capture", "Ambil Background (keluar dari frame dulu!)", bc_capture_clicked,
				   data);
	obs_properties_add_float_slider(p, "thresh", "Sensitivitas deteksi orang", 1, 50, 1);
	return p;
}

static uint32_t bc_width(void *data)
{
	struct bc_filter *f = data;
	obs_source_t *t = obs_filter_get_target(f->ctx);
	return t ? obs_source_get_base_width(t) : 0;
}

static uint32_t bc_height(void *data)
{
	struct bc_filter *f = data;
	obs_source_t *t = obs_filter_get_target(f->ctx);
	return t ? obs_source_get_base_height(t) : 0;
}

static void capture_background(struct bc_filter *f, uint32_t w, uint32_t h)
{
	obs_source_t *target = obs_filter_get_target(f->ctx);
	if (!target)
		return;

	gs_texrender_reset(f->bg_tex);
	if (gs_texrender_begin(f->bg_tex, w, h)) {
		struct vec4 clear;
		vec4_zero(&clear);
		gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
		gs_ortho(0.0f, (float)w, 0.0f, (float)h, -100.0f, 100.0f);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		obs_source_video_render(target);
		gs_blend_state_pop();
		gs_texrender_end(f->bg_tex);
		f->bg_valid = true;
	}
}

static void bc_render(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct bc_filter *f = data;

	uint32_t w = bc_width(f), h = bc_height(f);
	if (!f->effect || w == 0 || h == 0) {
		obs_source_skip_video_filter(f->ctx);
		return;
	}

	if (f->capture_next) {
		f->capture_next = false;
		capture_background(f, w, h);
	}

	if (!obs_source_process_filter_begin(f->ctx, GS_RGBA, OBS_NO_DIRECT_RENDERING))
		return;

	struct vec2 px, asp;
	vec2_set(&px, 1.0f / (float)w, 1.0f / (float)h);
	vec2_set(&asp, (float)w / (float)h, 1.0f);
	struct vec4 oval;
	vec4_set(&oval, f->oval_x, f->oval_y, f->oval_w, f->oval_h);

	gs_effect_set_vec2(f->p_px, &px);
	gs_effect_set_vec2(f->p_aspect, &asp);
	gs_effect_set_float(f->p_denoise, f->denoise);
	gs_effect_set_float(f->p_beauty, f->beauty);
	gs_effect_set_float(f->p_bright, f->bright);
	gs_effect_set_float(f->p_warm, f->warm);
	gs_effect_set_float(f->p_sharpen, f->sharpen);
	gs_effect_set_float(f->p_blur, f->blur);
	gs_effect_set_float(f->p_mode, (float)f->mode);
	gs_effect_set_vec4(f->p_oval, &oval);
	gs_effect_set_float(f->p_feather, f->feather);
	gs_effect_set_float(f->p_thresh, f->thresh);
	gs_effect_set_float(f->p_bgok, f->bg_valid ? 1.0f : 0.0f);

	gs_texture_t *bgt = f->bg_valid ? gs_texrender_get_texture(f->bg_tex) : NULL;
	if (bgt)
		gs_effect_set_texture(f->p_bg, bgt);

	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_process_filter_end(f->ctx, f->effect, w, h);
	gs_blend_state_pop();
}

static struct obs_source_info beauty_camera_filter = {
	.id = FILTER_ID,
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = bc_get_name,
	.create = bc_create,
	.destroy = bc_destroy,
	.update = bc_update,
	.get_defaults = bc_defaults,
	.get_properties = bc_properties,
	.video_render = bc_render,
	.get_width = bc_width,
	.get_height = bc_height,
};

bool obs_module_load(void)
{
	obs_register_source(&beauty_camera_filter);
	return true;
}

const char *obs_module_name(void)
{
	return "Beauty Camera";
}

const char *obs_module_description(void)
{
	return "Filter kamera: denoise, beauty, blur background";
}
