#include "settings.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

static uint32_t bcd8_to_u32(const uint8_t *p)
{
	return tyt_bcd8_le_get(p);
}

static void u32_to_bcd8(uint8_t *p, uint32_t val)
{
	if (val > 99999999u)
		val = 99999999u;
	tyt_bcd8_le_set(p, val);
}

static void read_ascii8(const uint8_t *p, char *out, size_t out_sz)
{
	size_t i, o = 0;
	if (!out || out_sz == 0)
		return;
	out[0] = '\0';
	for (i = 0; i < 8 && o + 1 < out_sz; i++) {
		if (p[i] == 0x00 || p[i] == 0xff)
			break;
		if (p[i] >= 0x20 && p[i] < 0x7f)
			out[o++] = (char)p[i];
	}
	out[o] = '\0';
}

static void write_ascii8(uint8_t *p, const char *s)
{
	size_t i = 0;
	memset(p, 0xff, 8);
	if (!s || !s[0])
		return;
	for (; s[i] && i < 8; i++)
		p[i] = (uint8_t)s[i];
	if (i < 8)
		p[i] = 0x00;
}

int tyt_settings_from_image(const struct tyt_image *img, struct cps_settings *out)
{
	const uint8_t *set;
	unsigned bcl, lock_t, tz;

	if (!img || !img->have || !out)
		return -1;
	set = tyt_image_ptr(img, TYT_ADDR_SETTINGS, TYT_SETTINGS_SIZE);
	if (!set)
		return -1;

	memset(out, 0, sizeof(*out));

	tyt_read_name(set + 0x00, 10, out->intro_line1, sizeof(out->intro_line1));
	tyt_read_name(set + 0x14, 10, out->intro_line2, sizeof(out->intro_line2));

	out->tx_mode = tyt_get_bits(set[0x40], 6, 2);
	out->tone_monitor = tyt_get_bits(set[0x40], 4, 1); /* open squelch */
	out->disable_all_leds = tyt_get_bits(set[0x40], 2, 1) ? 0 : 1;

	out->save_preamble = tyt_get_bits(set[0x41], 0, 1);
	out->power_save = tyt_get_bits(set[0x41], 1, 1); /* save-mode RX */
	out->disable_all_tones = tyt_get_bits(set[0x41], 2, 1) ? 0 : 1;
	out->ste = tyt_get_bits(set[0x41], 4, 1) ? 0 : 1; /* ch-free tone */
	out->key_lock = tyt_get_bits(set[0x41], 5, 1) ? 0 : 1; /* passwd/lock */
	out->talk_permit_digital = tyt_get_bits(set[0x41], 6, 1);
	out->talk_permit_analog = tyt_get_bits(set[0x41], 7, 1);

	out->intro_picture = tyt_get_bits(set[0x42], 4, 1);
	out->voice_announce = tyt_get_bits(set[0x42], 1, 1);
	out->key_tones = tyt_get_bits(set[0x42], 5, 1);
	out->mode_select_a = tyt_get_bits(set[0x43], 3, 1); /* 1=MR */
	out->mode_select_b = tyt_get_bits(set[0x43], 7, 1);

	out->tx_preamble_ms = (uint16_t)set[0x48] * 60u;
	out->group_hang_ms = (uint16_t)set[0x49] * 100u;
	out->private_hang_ms = (uint16_t)set[0x4a] * 100u;
	out->vox = set[0x4b];
	out->low_battery_s = (uint16_t)set[0x4e] * 5u;
	out->call_alert_s = (uint16_t)set[0x4f] * 5u;
	out->lone_worker_resp_min = set[0x50];
	out->lone_worker_remind_s = set[0x51];
	out->scan_hang_digital_ms = (uint16_t)set[0x53] * 100u;
	out->scan_hang_analog_ms = (uint16_t)set[0x54] * 100u;

	bcl = tyt_get_bits(set[0x55], 0, 2);
	out->lcd_timeout = (uint8_t)(bcl * 5u);

	lock_t = set[0x56];
	if (lock_t == 0xff) {
		out->keypad_lock_manual = 1;
		out->keypad_lock_time_s = 0;
	} else {
		out->keypad_lock_manual = 0;
		out->keypad_lock_time_s = (uint8_t)(lock_t * 5u);
	}

	out->channel_mode = (set[0x57] == 0xff) ? 1 : 0;

	out->power_on_password = bcd8_to_u32(set + 0x58);
	if (tyt_u32_le(set + 0x5c) == 0xffffffffu) {
		out->radio_prog_pw_enabled = 0;
		out->radio_prog_password = 0;
	} else {
		out->radio_prog_pw_enabled = 1;
		out->radio_prog_password = bcd8_to_u32(set + 0x5c);
	}
	read_ascii8(set + 0x60, out->pc_prog_password, sizeof(out->pc_prog_password));

	out->group_call_match = tyt_get_bits(set[0x6b], 0, 1);
	out->private_call_match = tyt_get_bits(set[0x6b], 1, 1);
	tz = tyt_get_bits(set[0x6b], 3, 5);
	out->timezone_hours = (int8_t)((int)tz - 12);

	out->channel_hang_ms = (uint16_t)set[0x90] * 100u;
	out->public_zone = tyt_get_bits(set[0x92], 2, 1);

	out->extra_dmr_id[0] = tyt_u24_le(set + 0x94);
	out->extra_dmr_id[1] = tyt_u24_le(set + 0x98);
	out->extra_dmr_id[2] = tyt_u24_le(set + 0x9c);

	out->mic_gain = tyt_get_bits(set[0xa0], 3, 3);
	out->edit_radio_id = tyt_get_bits(set[0xa0], 6, 1) ? 0 : 1;

	{
		const uint8_t *boot = tyt_image_ptr(img, TYT_ADDR_BOOT, TYT_BOOT_SIZE);
		if (boot) {
			out->boot_zone = boot[0x03];
			out->boot_channel_a = boot[0x04];
			out->boot_channel_b = boot[0x06];
		}
	}

	{
		const uint8_t *menu = tyt_image_ptr(img, TYT_ADDR_MENU, TYT_MENU_SIZE);
		if (menu) {
			out->menu_hang_s = menu[0x00];
			out->menu_text_message = tyt_get_bits(menu[0x01], 0, 1);
			out->menu_call_alert = tyt_get_bits(menu[0x01], 1, 1);
			out->menu_contact_edit = tyt_get_bits(menu[0x01], 2, 1);
			out->menu_manual_dial = tyt_get_bits(menu[0x01], 3, 1);
			out->menu_radio_check = tyt_get_bits(menu[0x01], 4, 1);
			out->menu_remote_monitor = tyt_get_bits(menu[0x01], 5, 1);
			out->menu_radio_enable = tyt_get_bits(menu[0x01], 6, 1);
			out->menu_radio_disable = tyt_get_bits(menu[0x01], 7, 1);
			out->menu_scan = tyt_get_bits(menu[0x02], 1, 1);
			out->menu_scan_edit = tyt_get_bits(menu[0x02], 2, 1);
			out->menu_call_log_missed = tyt_get_bits(menu[0x02], 3, 1);
			out->menu_call_log_answered = tyt_get_bits(menu[0x02], 4, 1);
			out->menu_call_log_outgoing = tyt_get_bits(menu[0x02], 5, 1);
			out->menu_talkaround = tyt_get_bits(menu[0x02], 6, 1);
			out->menu_alert_tone = tyt_get_bits(menu[0x02], 7, 1);
			out->menu_power = tyt_get_bits(menu[0x03], 0, 1);
			out->menu_backlight = tyt_get_bits(menu[0x03], 1, 1);
			out->menu_boot_screen = tyt_get_bits(menu[0x03], 2, 1);
			out->menu_keypad_lock = tyt_get_bits(menu[0x03], 3, 1);
			out->menu_led = tyt_get_bits(menu[0x03], 4, 1);
			out->menu_squelch = tyt_get_bits(menu[0x03], 5, 1);
			out->menu_vox = tyt_get_bits(menu[0x03], 7, 1);
			out->menu_password = tyt_get_bits(menu[0x04], 0, 1);
			out->menu_display_mode = tyt_get_bits(menu[0x04], 1, 1);
			out->menu_radio_prog = tyt_get_bits(menu[0x04], 2, 1) ? 0 : 1;
			out->menu_gps = tyt_get_bits(menu[0x04], 3, 1) ? 0 : 1;
			out->menu_recording = tyt_get_bits(menu[0x04], 5, 1);
			out->menu_group_call_match = tyt_get_bits(menu[0x05], 2, 1);
			out->menu_private_call_match = tyt_get_bits(menu[0x05], 3, 1);
			out->menu_hangtime_item = tyt_get_bits(menu[0x05], 4, 1);
			out->menu_tx_mode = tyt_get_bits(menu[0x05], 5, 1);
			out->menu_zone_settings = tyt_get_bits(menu[0x05], 6, 1);
			out->menu_new_zone = tyt_get_bits(menu[0x05], 7, 1);
			out->menu_edit_zone = tyt_get_bits(menu[0x06], 0, 1);
			out->menu_new_scan_list = tyt_get_bits(menu[0x06], 1, 1);
		}
	}

	{
		const uint8_t *btn = tyt_image_ptr(img, TYT_ADDR_BUTTON, TYT_BUTTON_SIZE);
		if (btn) {
			out->side_btn1_short = btn[0x02];
			out->side_btn1_long = btn[0x03];
			out->side_btn2_short = btn[0x04];
			out->side_btn2_long = btn[0x05];
			out->long_press_ms = (uint16_t)btn[0x11] * 250u;
			for (int i = 0; i < CPS_TYT_ONETOUCH; i++) {
				const uint8_t *ot = btn + 0x14 + i * 4;

				out->onetouch[i].action = (uint8_t)tyt_get_bits(ot[0], 0, 4);
				out->onetouch[i].type = (uint8_t)tyt_get_bits(ot[0], 4, 2);
				out->onetouch[i].message = ot[1];
				out->onetouch[i].contact = tyt_u16_le(ot + 2);
			}
		}
	}
	return 0;
}

int tyt_settings_to_image(struct tyt_image *img, const struct cps_settings *in)
{
	uint8_t *set;
	unsigned bcl, vox, mic, tz;

	if (!img || !in)
		return -1;
	if (tyt_image_alloc(img) != 0)
		return -1;
	set = tyt_image_ptr_mut(img, TYT_ADDR_SETTINGS, TYT_SETTINGS_SIZE);
	if (!set)
		return -1;

	tyt_write_name(set + 0x00, 10, in->intro_line1);
	tyt_write_name(set + 0x14, 10, in->intro_line2);

	tyt_set_bits(&set[0x40], 6, 2, in->tx_mode & 3);
	tyt_set_bits(&set[0x40], 4, 1, in->tone_monitor ? 1 : 0);
	tyt_set_bits(&set[0x40], 2, 1, in->disable_all_leds ? 0 : 1);

	tyt_set_bits(&set[0x41], 0, 1, in->save_preamble ? 1 : 0);
	tyt_set_bits(&set[0x41], 1, 1, in->power_save ? 1 : 0);
	tyt_set_bits(&set[0x41], 2, 1, in->disable_all_tones ? 0 : 1);
	tyt_set_bits(&set[0x41], 4, 1, in->ste ? 0 : 1);
	tyt_set_bits(&set[0x41], 5, 1, in->key_lock ? 0 : 1);
	tyt_set_bits(&set[0x41], 6, 1, in->talk_permit_digital ? 1 : 0);
	tyt_set_bits(&set[0x41], 7, 1, in->talk_permit_analog ? 1 : 0);

	tyt_set_bits(&set[0x42], 4, 1, in->intro_picture ? 1 : 0);
	tyt_set_bits(&set[0x42], 1, 1, in->voice_announce ? 1 : 0);
	tyt_set_bits(&set[0x42], 5, 1, in->key_tones ? 1 : 0);
	tyt_set_bits(&set[0x43], 3, 1, in->mode_select_a ? 1 : 0);
	tyt_set_bits(&set[0x43], 7, 1, in->mode_select_b ? 1 : 0);

	{
		unsigned v = in->tx_preamble_ms / 60u;
		if (v > 144)
			v = 144;
		set[0x48] = (uint8_t)v;
	}
	{
		unsigned v = in->group_hang_ms / 100u;
		if (v > 70)
			v = 70;
		set[0x49] = (uint8_t)v;
	}
	{
		unsigned v = in->private_hang_ms / 100u;
		if (v > 70)
			v = 70;
		set[0x4a] = (uint8_t)v;
	}
	vox = in->vox;
	if (vox < 1)
		vox = 1;
	if (vox > 10)
		vox = 10;
	set[0x4b] = (uint8_t)vox;
	{
		unsigned v = in->low_battery_s / 5u;
		if (v > 127)
			v = 127;
		set[0x4e] = (uint8_t)v;
	}
	{
		unsigned v = in->call_alert_s / 5u;
		if (v > 240)
			v = 240;
		set[0x4f] = (uint8_t)v;
	}
	set[0x50] = in->lone_worker_resp_min;
	set[0x51] = in->lone_worker_remind_s;
	{
		unsigned v = in->scan_hang_digital_ms / 100u;
		if (v > 100)
			v = 100;
		set[0x53] = (uint8_t)v;
	}
	{
		unsigned v = in->scan_hang_analog_ms / 100u;
		if (v > 100)
			v = 100;
		set[0x54] = (uint8_t)v;
	}

	if (in->lcd_timeout == 0)
		bcl = 0;
	else {
		bcl = in->lcd_timeout / 5u;
		if (bcl < 1)
			bcl = 1;
		if (bcl > 3)
			bcl = 3;
	}
	tyt_set_bits(&set[0x55], 0, 2, (uint8_t)bcl);

	if (in->keypad_lock_manual)
		set[0x56] = 0xff;
	else {
		unsigned v = in->keypad_lock_time_s / 5u;
		if (v < 1)
			v = 1;
		if (v > 3)
			v = 3;
		set[0x56] = (uint8_t)v;
	}

	set[0x57] = in->channel_mode ? 0xff : 0x00;

	u32_to_bcd8(set + 0x58, in->power_on_password);
	if (in->radio_prog_pw_enabled)
		u32_to_bcd8(set + 0x5c, in->radio_prog_password);
	else
		tyt_put_u32_le(set + 0x5c, 0xffffffffu);
	write_ascii8(set + 0x60, in->pc_prog_password);

	tyt_set_bits(&set[0x6b], 0, 1, in->group_call_match ? 1 : 0);
	tyt_set_bits(&set[0x6b], 1, 1, in->private_call_match ? 1 : 0);
	tz = (unsigned)((int)in->timezone_hours + 12);
	if (tz > 31)
		tz = 12;
	tyt_set_bits(&set[0x6b], 3, 5, (uint8_t)tz);

	{
		unsigned v = in->channel_hang_ms / 100u;
		if (v > 255)
			v = 255;
		set[0x90] = (uint8_t)v;
	}
	tyt_set_bits(&set[0x92], 2, 1, in->public_zone ? 1 : 0);

	tyt_put_u24_le(set + 0x94, in->extra_dmr_id[0]);
	set[0x97] = 0;
	tyt_put_u24_le(set + 0x98, in->extra_dmr_id[1]);
	set[0x9b] = 0;
	tyt_put_u24_le(set + 0x9c, in->extra_dmr_id[2]);
	set[0x9f] = 0;

	mic = in->mic_gain > 6 ? 6 : in->mic_gain;
	tyt_set_bits(&set[0xa0], 3, 3, (uint8_t)mic);
	tyt_set_bits(&set[0xa0], 6, 1, in->edit_radio_id ? 0 : 1);

	{
		uint8_t *boot = tyt_image_ptr_mut(img, TYT_ADDR_BOOT, TYT_BOOT_SIZE);
		if (boot) {
			if (in->boot_zone >= 1)
				boot[0x03] = in->boot_zone;
			if (in->boot_channel_a >= 1)
				boot[0x04] = in->boot_channel_a;
			if (in->boot_channel_b >= 1)
				boot[0x06] = in->boot_channel_b;
		}
	}

	{
		uint8_t *menu = tyt_image_ptr_mut(img, TYT_ADDR_MENU, TYT_MENU_SIZE);
		if (menu) {
			menu[0x00] = in->menu_hang_s;
			tyt_set_bits(&menu[0x01], 0, 1, in->menu_text_message ? 1 : 0);
			tyt_set_bits(&menu[0x01], 1, 1, in->menu_call_alert ? 1 : 0);
			tyt_set_bits(&menu[0x01], 2, 1, in->menu_contact_edit ? 1 : 0);
			tyt_set_bits(&menu[0x01], 3, 1, in->menu_manual_dial ? 1 : 0);
			tyt_set_bits(&menu[0x01], 4, 1, in->menu_radio_check ? 1 : 0);
			tyt_set_bits(&menu[0x01], 5, 1, in->menu_remote_monitor ? 1 : 0);
			tyt_set_bits(&menu[0x01], 6, 1, in->menu_radio_enable ? 1 : 0);
			tyt_set_bits(&menu[0x01], 7, 1, in->menu_radio_disable ? 1 : 0);
			tyt_set_bits(&menu[0x02], 1, 1, in->menu_scan ? 1 : 0);
			tyt_set_bits(&menu[0x02], 2, 1, in->menu_scan_edit ? 1 : 0);
			tyt_set_bits(&menu[0x02], 3, 1, in->menu_call_log_missed ? 1 : 0);
			tyt_set_bits(&menu[0x02], 4, 1, in->menu_call_log_answered ? 1 : 0);
			tyt_set_bits(&menu[0x02], 5, 1, in->menu_call_log_outgoing ? 1 : 0);
			tyt_set_bits(&menu[0x02], 6, 1, in->menu_talkaround ? 1 : 0);
			tyt_set_bits(&menu[0x02], 7, 1, in->menu_alert_tone ? 1 : 0);
			tyt_set_bits(&menu[0x03], 0, 1, in->menu_power ? 1 : 0);
			tyt_set_bits(&menu[0x03], 1, 1, in->menu_backlight ? 1 : 0);
			tyt_set_bits(&menu[0x03], 2, 1, in->menu_boot_screen ? 1 : 0);
			tyt_set_bits(&menu[0x03], 3, 1, in->menu_keypad_lock ? 1 : 0);
			tyt_set_bits(&menu[0x03], 4, 1, in->menu_led ? 1 : 0);
			tyt_set_bits(&menu[0x03], 5, 1, in->menu_squelch ? 1 : 0);
			tyt_set_bits(&menu[0x03], 7, 1, in->menu_vox ? 1 : 0);
			tyt_set_bits(&menu[0x04], 0, 1, in->menu_password ? 1 : 0);
			tyt_set_bits(&menu[0x04], 1, 1, in->menu_display_mode ? 1 : 0);
			tyt_set_bits(&menu[0x04], 2, 1, in->menu_radio_prog ? 0 : 1);
			tyt_set_bits(&menu[0x04], 3, 1, in->menu_gps ? 0 : 1);
			tyt_set_bits(&menu[0x04], 5, 1, in->menu_recording ? 1 : 0);
			tyt_set_bits(&menu[0x05], 2, 1, in->menu_group_call_match ? 1 : 0);
			tyt_set_bits(&menu[0x05], 3, 1, in->menu_private_call_match ? 1 : 0);
			tyt_set_bits(&menu[0x05], 4, 1, in->menu_hangtime_item ? 1 : 0);
			tyt_set_bits(&menu[0x05], 5, 1, in->menu_tx_mode ? 1 : 0);
			tyt_set_bits(&menu[0x05], 6, 1, in->menu_zone_settings ? 1 : 0);
			tyt_set_bits(&menu[0x05], 7, 1, in->menu_new_zone ? 1 : 0);
			tyt_set_bits(&menu[0x06], 0, 1, in->menu_edit_zone ? 1 : 0);
			tyt_set_bits(&menu[0x06], 1, 1, in->menu_new_scan_list ? 1 : 0);
		}
	}

	{
		uint8_t *btn = tyt_image_ptr_mut(img, TYT_ADDR_BUTTON, TYT_BUTTON_SIZE);
		if (btn) {
			unsigned v;

			btn[0x02] = in->side_btn1_short;
			btn[0x03] = in->side_btn1_long;
			btn[0x04] = in->side_btn2_short;
			btn[0x05] = in->side_btn2_long;
			v = in->long_press_ms / 250u;
			if (v > 255)
				v = 255;
			btn[0x11] = (uint8_t)v;
			for (int i = 0; i < CPS_TYT_ONETOUCH; i++) {
				uint8_t *ot = btn + 0x14 + i * 4;
				uint8_t type = in->onetouch[i].type;
				uint8_t action = in->onetouch[i].action;

				if (type > 2)
					type = 0;
				ot[0] = 0;
				tyt_set_bits(&ot[0], 0, 4, action & 0x0f);
				tyt_set_bits(&ot[0], 4, 2, type);
				tyt_set_bits(&ot[0], 6, 2, 3); /* qdmr clear() sets these */
				ot[1] = in->onetouch[i].message;
				tyt_put_u16_le(ot + 2, in->onetouch[i].contact);
			}
		}
	}
	return 0;
}
