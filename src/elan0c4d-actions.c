/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Verify and identify capture one usable finger frame (elan0c4d-capture.c)
 * and then ask the comparator (elan0c4d-match.c), which logs its score.
 */
#include "elan0c4d-actions.h"
#include "elan0c4d-ops.h"

static ElanFrame
frame_of (FpiDeviceElan0c4d *self)
{
  return (ElanFrame) { self->frame, self->background, ELAN_WIDTH, ELAN_HEIGHT };
}

/* Suspend stops the capture by cancelling its transfers. Keep the action alive
 * and finish the suspend request once the state machine has stopped. */
static gboolean
pause_if_suspending (FpDevice *dev, GError **error)
{
  FpiDeviceElan0c4d *self = FPI_DEVICE_ELAN0C4D (dev);

  if (!self->suspending)
    return FALSE;
  g_clear_error (error);
  self->suspending = FALSE;
  self->paused = TRUE;
  fpi_device_report_finger_status (dev, FP_FINGER_STATUS_NONE);
  fpi_device_suspend_complete (dev, NULL);
  return TRUE;
}

static void
verify_done (FpiSsm *ssm, FpDevice *dev, GError *error)
{
  FpiDeviceElan0c4d *self = FPI_DEVICE_ELAN0C4D (dev);
  ElanFrame frame = frame_of (self);
  g_autoptr(GBytes) tmpl = NULL;
  FpPrint *print = NULL;
  gboolean matched = FALSE;

  if (pause_if_suspending (dev, &error))
    return;

  fpi_device_get_verify_data (dev, &print);
  if (error == NULL)
    tmpl = elan_print_load (print, &error);
  if (error == NULL && elan_match_verify (&frame, tmpl, &matched, &error))
    {
      elan_io_end (dev);
      fpi_device_verify_report (dev, matched ? FPI_MATCH_SUCCESS : FPI_MATCH_FAIL, NULL, NULL);
      fpi_device_verify_complete (dev, NULL);
      return;
    }
  elan_log_error ("verify", error);
  elan_io_end (dev);
  fpi_device_verify_complete (dev, elan_error_to_device (error));
}

static void
identify_done (FpiSsm *ssm, FpDevice *dev, GError *error)
{
  FpiDeviceElan0c4d *self = FPI_DEVICE_ELAN0C4D (dev);
  ElanFrame frame = frame_of (self);
  GPtrArray *prints = NULL;
  FpPrint *found = NULL;

  if (pause_if_suspending (dev, &error))
    return;

  fpi_device_get_identify_data (dev, &prints);
  for (guint i = 0; error == NULL && found == NULL && i < prints->len; i++)
    {
      g_autoptr(GError) unusable = NULL;
      g_autoptr(GBytes) tmpl = elan_print_load (g_ptr_array_index (prints, i), &unusable);
      gboolean matched = FALSE;

      if (tmpl == NULL)  /* a print of another driver or format is just not a candidate */
        g_debug ("identify: print %u skipped: %s", i, unusable->message);
      else if (elan_match_verify (&frame, tmpl, &matched, &error) && matched)
        found = g_ptr_array_index (prints, i);
    }
  elan_io_end (dev);
  if (error)
    {
      elan_log_error ("identify", error);
      fpi_device_identify_complete (dev, elan_error_to_device (error));
      return;
    }
  fpi_device_identify_report (dev, found, NULL, NULL);
  fpi_device_identify_complete (dev, NULL);
}

void
elan_action_verify (FpDevice *dev)
{
  elan_action_begin (dev);
  fpi_ssm_start (elan_capture_ssm_new (dev), verify_done);
}

void
elan_action_identify (FpDevice *dev)
{
  elan_action_begin (dev);
  fpi_ssm_start (elan_capture_ssm_new (dev), identify_done);
}

/* Suspend while waiting for a finger: pause verify/identify; on resume the
 * capture starts over and re-initializes the sensor through its normal
 * prepare/recovery path. Enroll is not paused (libfprint cancels it). */
void
elan_suspend (FpDevice *dev)
{
  FpiDeviceElan0c4d *self = FPI_DEVICE_ELAN0C4D (dev);
  FpiDeviceAction action = fpi_device_get_current_action (dev);

  if (action != FPI_DEVICE_ACTION_VERIFY && action != FPI_DEVICE_ACTION_IDENTIFY)
    {
      g_info ("suspend during action %d is not supported", action);
      fpi_device_suspend_complete (dev, fpi_device_error_new (FP_DEVICE_ERROR_NOT_SUPPORTED));
      return;
    }

  g_info ("suspending during %s: pausing the capture",
          action == FPI_DEVICE_ACTION_VERIFY ? "verify" : "identify");
  self->suspending = TRUE;
  g_cancellable_cancel (elan_io_cancellable (dev));
}

void
elan_resume (FpDevice *dev)
{
  FpiDeviceElan0c4d *self = FPI_DEVICE_ELAN0C4D (dev);
  FpiDeviceAction action = fpi_device_get_current_action (dev);
  gboolean cancelled;

  g_info ("resuming %s after suspend",
          action == FPI_DEVICE_ACTION_VERIFY ? "verify" :
          action == FPI_DEVICE_ACTION_IDENTIFY ? "identify" : "action");

  self->suspending = FALSE;
  self->paused = FALSE;
  elan_io_begin (dev);
  cancelled = g_cancellable_is_cancelled (elan_io_cancellable (dev));
  fpi_device_resume_complete (dev, NULL);

  if (cancelled)
    {
      GError *error = g_error_new_literal (G_IO_ERROR, G_IO_ERROR_CANCELLED,
                                           "cancelled while suspended");

      elan_io_end (dev);
      if (action == FPI_DEVICE_ACTION_VERIFY)
        fpi_device_verify_complete (dev, error);
      else if (action == FPI_DEVICE_ACTION_IDENTIFY)
        fpi_device_identify_complete (dev, error);
      else
        g_error_free (error);
      return;
    }

  if (action == FPI_DEVICE_ACTION_VERIFY)
    fpi_ssm_start (elan_capture_ssm_new (dev), verify_done);
  else if (action == FPI_DEVICE_ACTION_IDENTIFY)
    fpi_ssm_start (elan_capture_ssm_new (dev), identify_done);
  else
    {
      g_warning ("unexpected action %d on resume", action);
      elan_io_end (dev);
    }
}
