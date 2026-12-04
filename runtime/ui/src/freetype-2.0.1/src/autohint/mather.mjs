#!/usr/bin/env node
//
// autohint math table builder
//
// Copyright 1996-2000 by
// David Turner, Robert Wilhelm, and Werner Lemberg.
//
// This file is part of the FreeType project, and may only be used, modified,
// and distributed under the terms of the FreeType project license,
// LICENSE.TXT.  By continuing to use, modify, or distribute this file you
// indicate that you have read the license and understand and accept it
// fully.
//
// Node.js port of the original mather.py. The output is the same.

const ag_pi = 256;

function printArctan(atanBits) {
  const atanBase = 1 << atanBits;
  console.log("  static AH_Angle  ag_arctan[1L << AG_ATAN_BITS] =");
  console.log("  {");
  let count = 0;
  let line = "   ";
  for (let n = 0; n < atanBase; n++) {
    const comma = n === atanBase - 1 ? "" : ",";
    const angle = (Math.atan(n / atanBase) / Math.PI) * ag_pi;
    line += " " + Math.trunc(angle + 0.5) + comma;
    if (++count === 8) {
      count = 0;
      console.log(line);
      line = "   ";
    }
  }
  if (count > 0) console.log(line);
  console.log("  };");
}

// This routine is not used currently.
function printSines() {
  console.log("  static FT_Fixed  ah_sines[AG_HALF_PI + 1] =");
  console.log("  {");
  let count = 0;
  let line = "   ";
  for (let n = 0; n < ag_pi / 2; n++) {
    const sinus = Math.sin((n * Math.PI) / ag_pi);
    line += " " + Math.trunc(65536.0 * sinus) + ",";
    if (++count === 8) {
      count = 0;
      console.log(line);
      line = "   ";
    }
  }
  if (count > 0) console.log(line);
  console.log("   65536");
  console.log("  };");
}

printArctan(8);
console.log();
