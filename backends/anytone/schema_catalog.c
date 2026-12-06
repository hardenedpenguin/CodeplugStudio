#include "schema_catalog.h"

#include <string.h>

#include "memmap_d878uv_v400.inc"
#include "memmap_d878uv2_v400.inc"
#include "memmap_d578uv_v121.inc"
#include "memmap_d868uve.inc"
#include "memmap_d6x2uv.inc"
#include "memmap_d6x2uv2.inc"

static const struct at_schema_id CATALOG[] = {
	{
		.key = "d878uv2_v4.00",
		.model_id = "D878UV2",
		.cps_firmware = "4.00",
		.json_name = "d878uv2_v4.00.json",
		.regions = AT_REGIONS_D878UV2_V400,
		.nregions = AT_REGIONS_D878UV2_V400_COUNT,
	},
	{
		.key = "d878uv_v4.00",
		.model_id = "D878UV",
		.cps_firmware = "4.00",
		.json_name = "d878uv_v4.00.json",
		.regions = AT_REGIONS_D878UV_V400,
		.nregions = AT_REGIONS_D878UV_V400_COUNT,
	},
	{
		.key = "d578uv_v1.21",
		.model_id = "D578UV",
		.cps_firmware = "1.21",
		.json_name = "d578uv_v1.21.json",
		.regions = AT_REGIONS_D578UV_V121,
		.nregions = AT_REGIONS_D578UV_V121_COUNT,
	},
	{
		/* D578UV Plus / II (USB Identify D578UV2, FW V2.xx) shares the same
		 * CPS map as D578UV / III (FW V1.xx); only firmware differs. */
		.key = "d578uv2_v1.21",
		.model_id = "D578UV2",
		.cps_firmware = "1.21",
		.json_name = "d578uv_v1.21.json",
		.regions = AT_REGIONS_D578UV_V121,
		.nregions = AT_REGIONS_D578UV_V121_COUNT,
	},
	{
		/* D868UV/E: 0x2000 channel banks, no roaming/AES/ARC4 of D878. */
		.key = "d868uve",
		.model_id = "D868UVE",
		.cps_firmware = "1.39",
		.json_name = "d868uve.json",
		.regions = AT_REGIONS_D868UVE,
		.nregions = AT_REGIONS_D868UVE_COUNT,
	},
	{
		/* BTECH DMR-6X2UV: D868 spine + ch-ext + roaming; AES/ARC4 at 0x025cxxxx. */
		.key = "d6x2uv",
		.model_id = "D6X2UV",
		.cps_firmware = "2.10",
		.json_name = "d6x2uv.json",
		.regions = AT_REGIONS_D6X2UV,
		.nregions = AT_REGIONS_D6X2UV_COUNT,
	},
	{
		/* BTECH DMR-6X2UV PRO: D6X2UV + APRS RX filter + GPS roaming zones. */
		.key = "d6x2uv2",
		.model_id = "D6X2UV2",
		.cps_firmware = "2.10",
		.json_name = "d6x2uv2.json",
		.regions = AT_REGIONS_D6X2UV2,
		.nregions = AT_REGIONS_D6X2UV2_COUNT,
	},
	{
		/* D168UV is D878UV-derived (STM32 USB); reuse D878UV dump map. */
		.key = "d168uv",
		.model_id = "D168UV",
		.cps_firmware = "1.11",
		.json_name = "d878uv_v4.00.json",
		.regions = AT_REGIONS_D878UV_V400,
		.nregions = AT_REGIONS_D878UV_V400_COUNT,
	},
};

static const size_t CATALOG_COUNT = sizeof(CATALOG) / sizeof(CATALOG[0]);

static int model_eq(const char *a, const char *b)
{
	return a && b && strcmp(a, b) == 0;
}

/* Normalize Identify aliases to catalog model_id. */
static const char *canonical_model(const char *model)
{
	if (!model || !model[0])
		return NULL;
	if (model_eq(model, "D878UV2") || model_eq(model, "D878UVII"))
		return "D878UV2";
	if (model_eq(model, "D878UV"))
		return "D878UV";
	if (model_eq(model, "D578UV") || model_eq(model, "D578UV3") ||
	    model_eq(model, "D578UVIII"))
		return "D578UV";
	/* Plus / II identifies as D578UV2; same CPS as D578UV/III. */
	if (model_eq(model, "D578UV2") || model_eq(model, "D578UVII"))
		return "D578UV2";
	if (model_eq(model, "D868UV") || model_eq(model, "D868UVE"))
		return "D868UVE";
	if (model_eq(model, "D6X2UV"))
		return "D6X2UV";
	if (model_eq(model, "D6X2UV2"))
		return "D6X2UV2";
	if (model_eq(model, "D168UV"))
		return "D168UV";
	return model;
}

const struct at_schema_id *at_schema_catalog(size_t *count)
{
	if (count)
		*count = CATALOG_COUNT;
	return CATALOG;
}

const struct at_schema_id *at_schema_lookup(const char *model)
{
	const char *canon = canonical_model(model);
	if (!canon)
		return NULL;

	for (size_t i = 0; i < CATALOG_COUNT; i++) {
		if (model_eq(CATALOG[i].model_id, canon))
			return &CATALOG[i];
	}
	return NULL;
}
