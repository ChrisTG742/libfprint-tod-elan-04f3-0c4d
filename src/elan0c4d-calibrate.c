/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Calibration (elan0c4d.py calibrate): read the bridge mean (40 24), then poll
 * 40 23 until its first byte is 0x03 ("Calibration Ready").
 *
 * rev 0x2410: always calibrates, polling every 10 ms, at most
 * ELAN_CALIBRATION_POLLS times (the reference flow, unchanged).
 *
 * rev 0x0401: polling 40 23 every 10 ms often never reaches 0x03, even for
 * 3 s, while the sensor needs no calibration at all most of the time. Like
 * libfprint's elan driver (elan_need_calibration), it first reads an empty
 * frame and only calibrates when the bridge mean is more than
 * ELAN_CALIBRATION_MAX_DELTA away from that frame's mean; then it polls every
 * ELAN_CALIBRATION_POLL_0401_MS, as the elan driver does. A frame that
 * shows a finger is never used to decide: calibrating with a finger on the
 * sensor left it returning black frames, so calibration waits for a later,
 * empty check (the capture itself copes with the resting finger).
 */
#include "elan0c4d-ops.h"

static const ElanCmd calib_mean_cmd = ELAN_QUERY ("calibration-mean", elan_cmd_calib_mean, 2, NULL);
static const ElanCmd calib_start_cmd = ELAN_QUERY ("calibration-start", elan_cmd_calib_start, 1, NULL);

enum { CAL_MEAN, CAL_IMAGE, CAL_NEED, CAL_POLL, CAL_CHECK, CAL_STATES };

typedef struct
{
  guint polls;
  guint bridge_mean;
} CalState;

static gboolean
uses_need_check (const FpiDeviceElan0c4d *self)
{
  return self->release == ELAN_RELEASE_0401 || self->release == ELAN_RELEASE_0187;
}

static guint
frame_mean (const FpiDeviceElan0c4d *self)
{
  guint64 sum = 0;

  for (guint i = 0; i < ELAN_PIXELS; i++)
    sum += self->frame[i];
  return (guint) (sum / ELAN_PIXELS);
}

static void
calibrate_handler (FpiSsm *ssm, FpDevice *dev)
{
  FpiDeviceElan0c4d *self = FPI_DEVICE_ELAN0C4D (dev);
  CalState *st = fpi_ssm_get_data (ssm);
  gboolean quirk = uses_need_check (self);
  guint max_polls = quirk ? ELAN_CALIBRATION_POLLS_0401 : ELAN_CALIBRATION_POLLS;
  guint poll_ms = quirk ? ELAN_CALIBRATION_POLL_0401_MS : ELAN_CALIBRATION_POLL_MS;

  switch (fpi_ssm_get_cur_state (ssm))
    {
    case CAL_MEAN:
      fpi_ssm_start_subsm (ssm, elan_cmd_ssm_new (dev, &calib_mean_cmd));
      break;

    case CAL_IMAGE:
      st->bridge_mean = ((guint) self->resp[0] << 8) | self->resp[1];
      if (!quirk)
        fpi_ssm_jump_to_state (ssm, CAL_POLL);
      else
        fpi_ssm_start_subsm (ssm, elan_image_ssm_new (dev, NULL));
      break;

    case CAL_NEED:
      {
        guint bg = frame_mean (self);
        guint delta = bg > st->bridge_mean ? bg - st->bridge_mean : st->bridge_mean - bg;

        if (elan_quality_assess (self->frame, ELAN_WIDTH, ELAN_HEIGHT).kind == ELAN_FRAME_FINGER)
          {
            g_info ("finger on the sensor (frame mean %u): calibration postponed", bg);
            fpi_ssm_mark_completed (ssm);
            return;
          }
        if (delta <= ELAN_CALIBRATION_MAX_DELTA)
          {
            g_info ("calibration not needed (bridge mean %u, frame mean %u, delta %u)",
                    st->bridge_mean, bg, delta);
            fpi_ssm_mark_completed (ssm);
            return;
          }
        g_info ("calibrating (bridge mean %u, frame mean %u, delta %u)", st->bridge_mean, bg, delta);
        fpi_ssm_next_state (ssm);
      }
      break;

    case CAL_POLL:
      st->polls++;
      fpi_ssm_start_subsm (ssm, elan_cmd_ssm_new (dev, &calib_start_cmd));
      break;

    default:
      if (self->resp[0] == ELAN_CALIBRATION_READY)
        {
          g_info ("calibration ready after %u polls", st->polls);
          fpi_ssm_mark_completed (ssm);
        }
      else if (st->polls >= max_polls)
        fpi_ssm_mark_failed (ssm, g_error_new (ELAN_ERROR, ELAN_ERROR_CALIBRATION,
                                               "calibration never reached 0x03 (%u polls)", st->polls));
      else
        fpi_ssm_jump_to_state_delayed (ssm, CAL_POLL, poll_ms);
    }
}

FpiSsm *
elan_calibrate_ssm_new (FpDevice *dev, gconstpointer arg)
{
  FpiSsm *ssm = fpi_ssm_new_full (dev, calibrate_handler, CAL_STATES, CAL_STATES, "elan-calibrate");

  fpi_ssm_set_data (ssm, g_new0 (CalState, 1), g_free);
  return ssm;
}
