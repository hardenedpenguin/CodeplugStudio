#include <stdio.h>
#include <stdlib.h>

#include "image.h"
#include "codeplug.h"

int main(int argc, char **argv)
{
    struct at_image img;
    struct at_codeplug cp;
    struct at_codeplug parsed;
    char *json = NULL;
    int rc = EXIT_FAILURE;

    if (argc != 5) {
        fprintf(stderr,
            "Usage: %s original copy direct json\n",
            argv[0]);
        return EXIT_FAILURE;
    }

    at_image_init(&img);
    at_codeplug_init(&cp);
    at_codeplug_init(&parsed);

    if (at_image_load(&img, argv[1]) != 0)
        goto done;

    /* Test A: binary load and save. */

    if (at_image_save(&img, argv[2]) != 0)
        goto done;

    puts("Test A: output generated");

    /* Decode the original image. */

    if (at_codeplug_from_image(&cp, &img) != 0)
        goto done;

    printf("Decoded channels:  %d\n", cp.nchannels);
    printf("Decoded contacts:  %d\n", cp.ncontacts);
    printf("Decoded radio IDs: %d\n", cp.nradio_ids);
    printf("Decoded zones:     %d\n", cp.nzones);
    printf("Decoded scans:     %d\n", cp.nscan_lists);
    printf("Decoded RX groups: %d\n", cp.nrx_groups);

    /* Prepare JSON representation. */

    json = at_codeplug_to_json(&cp);

    if (!json)
        goto done;

    if (at_codeplug_from_json(&parsed, json) != 0)
        goto done;

    /* Test B: direct structured round trip. */

    if (at_codeplug_to_image(&cp, &img) != 0)
        goto done;

    if (at_image_save(&img, argv[3]) != 0)
        goto done;

    puts("Test B: output generated");

    /* Reload the unmodified original for Test C. */

    at_image_free(&img);
    at_image_init(&img);

    if (at_image_load(&img, argv[1]) != 0)
        goto done;

    /* Test C: JSON round trip. */

    if (at_codeplug_to_image(&parsed, &img) != 0)
        goto done;

    if (at_image_save(&img, argv[4]) != 0)
        goto done;

    puts("Test C: output generated");

    rc = EXIT_SUCCESS;

done:
    free(json);
    at_codeplug_free(&parsed);
    at_codeplug_free(&cp);
    at_image_free(&img);

    if (rc != EXIT_SUCCESS)
        fprintf(stderr, "Regression harness failed\n");

    return rc;
}
