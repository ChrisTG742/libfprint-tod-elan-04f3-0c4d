/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* The comparator on synthetic surfaces: the same surface is accepted, any other refused. */
#include "fpi-device.h"
#include "elan0c4d-match.h"
#include "synth.h"
#include "test-match.h"

static gboolean
verify_surface (GBytes *tmpl, guint32 seed, guint dx, guint dy)
{
  static guint16 px[ELAN_PIXELS];
  ElanFrame frame = { px, px, ELAN_WIDTH, ELAN_HEIGHT };
  gboolean matched = FALSE;
  g_autoptr(GError) error = NULL;

  synth_texture (px, seed, dx, dy);
  g_assert_true (elan_match_verify (&frame, tmpl, &matched, &error));
  g_assert_no_error (error);
  return matched;
}

static void
test_same_surface_matches (void)
{
  g_autoptr(GBytes) tmpl = enroll_surface (7);

  g_assert_true (verify_surface (tmpl, 7, 5, 3));    /* near the first contact */
  g_assert_true (verify_surface (tmpl, 7, 30, 18));  /* between two contacts */
}

static void
test_other_surface_is_refused (void)
{
  g_autoptr(GBytes) tmpl = enroll_surface (7);

  for (guint32 seed = 100; seed < 110; seed++)
    g_assert_false (verify_surface (tmpl, seed, 5, 3));
}

static gint
overlap_with_first_shot (guint32 seed, guint dx, guint dy)
{
  static guint16 enrolled[ELAN_PIXELS], probe[ELAN_PIXELS];
  ElanFrame first = { enrolled, enrolled, ELAN_WIDTH, ELAN_HEIGHT };
  ElanFrame frame = { probe, probe, ELAN_WIDTH, ELAN_HEIGHT };
  g_autoptr(GError) error = NULL;
  gint best = -1;

  synth_texture (enrolled, 7, 0, 0);
  synth_texture (probe, seed, dx, dy);
  g_assert_true (elan_match_overlap (&first, 1, &frame, &best, &error));
  g_assert_no_error (error);
  return best;
}

/* Enroll guidance: the same area scores far above a new area or another surface. */
static void
test_overlap_tells_new_area (void)
{
  gint same = overlap_with_first_shot (7, 1, 1);
  gint far = overlap_with_first_shot (7, 44, 50);
  gint other = overlap_with_first_shot (100, 0, 0);

  g_test_message ("overlap: same area %d, new area %d, other surface %d", same, far, other);
  g_assert_cmpint (same, >, far);
  g_assert_cmpint (same, >, other);
  g_assert_cmpint (far, <, ELAN_MATCH_MIN_INLIERS);
  g_assert_cmpint (other, <, ELAN_MATCH_MIN_INLIERS);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/match/same-surface-matches", test_same_surface_matches);
  g_test_add_func ("/match/other-surface-is-refused", test_other_surface_is_refused);
  g_test_add_func ("/match/overlap-tells-new-area", test_overlap_tells_new_area);
  return g_test_run ();
}
