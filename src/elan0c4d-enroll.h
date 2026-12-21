/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Enroll in several touches, like a phone (elan0c4d-stages.c, elan0c4d-enroll.c). */
#pragma once

#include "elan0c4d-ops.h"

#define ELAN_ENROLL_STAGES 20
#define ELAN_ENROLL_COVERAGE_MIN 0.8  /* a stage needs more finger than a usable frame (0.6) */
/* rev 0x0401: 20 of 35 rejected touches had 0.70-0.79, and the template still verified 9/10 at 8 */
#define ELAN_ENROLL_COVERAGE_MIN_0401 0.7
#define ELAN_ENROLL_SIMILAR_MAX 0.9   /* correlation with the previous stage from which it is the same touch */
/*
 * A touch whose best match with the touches already accepted reaches this
 * many consistent keypoints shows an area that is already enrolled: it is
 * rejected (remove and retry) so the user moves the finger. Measured on rev
 * 0x0401: scores rise during an enroll as the small sensor (150x52) runs out
 * of new finger area, so 25 rejected 32 touches for 20 accepted; clear
 * repeats score 40-55. After ELAN_ENROLL_OVERLAP_STRIKES rejections in a row
 * the touch is accepted anyway, so the enroll never drags on.
 */
#define ELAN_ENROLL_OVERLAP_MAX 40
#define ELAN_ENROLL_OVERLAP_STRIKES 2
#define ELAN_LIFT_POLL_MS 150         /* pause between frames while waiting for the finger to go */
#define ELAN_PRINT_FORMAT 2           /* version of the data stored in the print (elan0c4d-print.c) */

/* The touches accepted so far; frame and background as captured, plus their 8-bit image. */
struct _ElanEnrollment
{
  guint   n;
  guint   overlap_strikes;  /* overlap rejections in a row */
  guint16 pixels[ELAN_ENROLL_STAGES][ELAN_PIXELS];
  guint16 background[ELAN_ENROLL_STAGES][ELAN_PIXELS];
  guint8  normalized[ELAN_ENROLL_STAGES][ELAN_PIXELS];
};

/* Capture, report progress, wait for the lift, again; the stages are left in self->enrollment. */
FpiSsm *elan_stages_ssm_new (FpDevice *dev);

/* Print data (format, width, height, stage count, template; never images) and back; parse checks it. */
GVariant *elan_print_data_new (const ElanEnrollment *enrollment, GBytes *tmpl);
gboolean  elan_print_data_parse (GVariant *data, GBytes **tmpl, GError **error);
