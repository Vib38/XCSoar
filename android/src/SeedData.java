// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

package org.xcsoar;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

import android.content.Context;
import android.content.res.AssetManager;
import android.util.Log;

/**
 * Test builds only: copy the files bundled under "assets/seed" into
 * the data directory on first launch.  Existing files are never
 * overwritten.
 */
final class SeedData {
  private static final String TAG = "XCSoar";

  static void copy(Context context) {
    File[] dirs = context.getExternalMediaDirs();
    if (dirs == null || dirs.length == 0 || dirs[0] == null)
      return;

    File dest = dirs[0];
    dest.mkdirs();

    AssetManager assets = context.getAssets();
    try {
      String[] names = assets.list("seed");
      if (names == null)
        return;

      byte[] buffer = new byte[256 * 1024];
      for (String name : names) {
        File file = new File(dest, name);
        if (file.exists())
          continue;

        File tmp = new File(dest, name + ".tmp");
        try (InputStream in = assets.open("seed/" + name);
             OutputStream out = new FileOutputStream(tmp)) {
          int n;
          while ((n = in.read(buffer)) > 0)
            out.write(buffer, 0, n);
        }
        tmp.renameTo(file);
        Log.i(TAG, "Seeded " + file);
      }
    } catch (IOException e) {
      Log.e(TAG, "Failed to seed data", e);
    }
  }
}
