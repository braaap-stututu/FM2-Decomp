/* Builds a tyre table (param_r3) from its source data (param_r4): rows of 0x66 floats, each with its peak and the
   column the peak is at. The tyre force 826660C8 reads these tables (stride 0x66).
   table: [0],[1] first and last row's axis value, [4] row step, [5] 1/step, [6] rows (int), [7] 0, [8] last column's
   axis value, [9] column step, [10] 1/step, [0xb] columns (int); row n at 0xc + 0x66 n: peak's axis value, peak, values.
   Ghidra typed the integer counts as floats, so its conversions and its bit copies print alike. */
void FUN_8266e318(float *param_r3,float *param_r4,double param_f1,double param_f2)
{
  uint rows;
  uint cols;
  uint row;
  uint col;
  uint peakcol;
  float unit;
  float zero;
  float one;
  float step;
  float peak;
  float value;
  float lo;
  float span;
  float cross;
  float first;
  float last;
  float x;
  float limit;
  float *src;
  float *dst;

  unit = DAT_82123050;
  zero = DAT_8200127c;
  one = DAT_820014b8;
  *param_r3 = param_r4[2] * unit;
  param_r3[1] = param_r4[3] * unit;
  rows = *(uint *)param_r4;
  param_r3[7] = zero;
  *(uint *)(param_r3 + 6) = rows;
  step = (param_r3[1] - *param_r3) / (float)(uint)(rows - 1);
  param_r3[4] = step;
  param_r3[5] = one / step;
  param_r3[8] = (float)((double)param_r4[1] * param_f2);
  cols = *(uint *)(param_r4 + 5);
  *(uint *)(param_r3 + 0xb) = cols;
  step = param_r3[8] / (float)(uint)(cols - 1);
  param_r3[9] = step;
  param_r3[10] = one / step;
  row = 0;
  if (rows != 0) {
    dst = param_r3 + 0xd;
    src = param_r4 + 7;
    do {
      peak = zero;
      peakcol = 0;
      col = 0;
      if (*(uint *)(param_r3 + 0xb) != 0) {
        do {
          value = (float)((double)(src[-1] * src[col]) * param_f1);
          dst[col + 1] = value;
          if (peak < value) {
            peak = value;
            peakcol = col;
          }
          col = col + 1;
        } while (col < *(uint *)(param_r3 + 0xb));
      }
      *dst = peak;
      row = row + 1;
      src = src + 0x66;
      dst[-1] = (float)peakcol * param_r3[9] + param_r3[7];
      dst = dst + 0x66;
    } while (row < *(uint *)(param_r3 + 6));
  }
  lo = *param_r3;
  first = param_r4[6];
  last = param_r4[0x6c];
  if ((param_r3[1] <= lo) || (first <= last)) {
    param_r3[2] = zero;
    limit = param_r4[4] * unit;
  }
  else {
    span = param_r3[1] - lo;
    cross = last * lo;
    x = (-first - (first * lo - cross) / span) * (span / ((last - first) * DAT_820014bc));
    param_r3[2] = x;
    limit = param_r4[4] * unit;
    if (x - limit < 0.0) {
      limit = x;
    }
  }
  param_r3[3] = limit;
  return;
}
