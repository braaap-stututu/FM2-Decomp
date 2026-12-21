/* CCarDynamics virtual (+0x4E0 base): takes the world vector at this+0x9B0 into the car's frame (vf 0x354), divides
   its x and z by two clamped factors, and takes it back (vf 0x350) into *param_r3.
   Ghidra dropped the factors, FUN_82660800's result and both divisions: it lost the stores into the vector it passes. */
uint FUN_82661a70(uint param_r3,int *param_r4,undefined4 param_r5,undefined4 param_r6,
                  undefined4 param_r7,undefined4 param_r8,undefined4 param_r9,undefined4 param_r10)
{
  int car;
  float scale;
  float xf;
  float zf;
  double hi;
  double lo;
  double x;
  double z;
  undefined4 *out;
  float local_60 [4];
  undefined4 local_50 [4];

  car = param_r4[0x21c];
  scale = *(float *)(car + 0x44);
  xf = (float)((double)FUN_82660800(param_r4 + -0x138) * (double)scale);
  zf = *(float *)(car + 0x50) * scale;
  hi = *(double *)0x82004908; /* 10 */
  lo = *(double *)0x82001f88; /* 0.01 */
  x = (double)(float)hi;
  if (xf - (float)hi < 0.0) {
    x = (double)xf;
  }
  z = (double)(float)hi;
  if (zf - (float)hi < 0.0) {
    z = (double)zf;
  }
  (**(code **)(*param_r4 + 0x354))((int)param_r4,local_60,(int)param_r4 + 0x9b0);
  if ((float)(x - lo) < 0.0) {
    x = lo;
  }
  if ((float)(z - lo) < 0.0) {
    z = lo;
  }
  local_60[0] = (float)((double)local_60[0] / x);
  local_60[2] = (float)((double)local_60[2] / z);
  (**(code **)(*param_r4 + 0x350))((int)param_r4,local_50,local_60);
  out = (undefined4 *)(param_r3 & 0xfffffff0);
  *out = local_50[0];
  out[1] = local_50[1];
  out[2] = local_50[2];
  out[3] = local_50[3];
  return param_r3;
}
