/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Each action gets its own cancellable for the transfers. Cancelling the
 * action in libfprint (fprintd stop, timeout) is forwarded to it. Suspend
 * cancels it directly without cancelling libfprint's action cancellable, so
 * the capture can be paused and a fresh cancellable made after resume.
 */
#include "elan0c4d-ops.h"

static void
external_cancelled (GCancellable *cancellable, gpointer data)
{
  FpiDeviceElan0c4d *self = data;

  if (self->io_cancel)
    g_cancellable_cancel (self->io_cancel);
}

static void
disconnect_external (FpiDeviceElan0c4d *self)
{
  if (self->external_cancel == NULL)
    return;
  if (self->external_cancel_id != 0)
    g_cancellable_disconnect (self->external_cancel, self->external_cancel_id);
  self->external_cancel_id = 0;
  g_clear_object (&self->external_cancel);
}

void
elan_io_begin (FpDevice *dev)
{
  FpiDeviceElan0c4d *self = FPI_DEVICE_ELAN0C4D (dev);
  GCancellable *external;

  disconnect_external (self);
  g_clear_object (&self->io_cancel);
  self->io_cancel = g_cancellable_new ();

  external = fpi_device_get_cancellable (dev);
  if (external)
    {
      self->external_cancel = g_object_ref (external);
      self->external_cancel_id = g_cancellable_connect (external, G_CALLBACK (external_cancelled),
                                                         self, NULL);
    }
}

void
elan_io_end (FpDevice *dev)
{
  FpiDeviceElan0c4d *self = FPI_DEVICE_ELAN0C4D (dev);

  disconnect_external (self);
  g_clear_object (&self->io_cancel);
}

GCancellable *
elan_io_cancellable (FpDevice *dev)
{
  FpiDeviceElan0c4d *self = FPI_DEVICE_ELAN0C4D (dev);

  if (self->io_cancel == NULL)
    elan_io_begin (dev);
  return self->io_cancel;
}

void
elan_action_begin (FpDevice *dev)
{
  FpiDeviceElan0c4d *self = FPI_DEVICE_ELAN0C4D (dev);

  self->suspending = FALSE;
  self->paused = FALSE;
  elan_io_begin (dev);
}
