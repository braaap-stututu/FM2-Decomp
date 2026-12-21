/* Copies a car's tuning values (param_r5) into its display/setup record (param_r4).
   Ghidra moved the store of 2 into a stack slot ahead of the read through a pointer to that slot: min(value, 2). */
void FUN_82656750(int param_r3,int param_r4,int param_r5)
{
  float scale;
  double sum;
  double height;
  uint level;

  *(undefined4 *)(param_r4 + 0xe4) = *(undefined4 *)(param_r5 + 0x620);
  *(undefined4 *)(param_r4 + 0xf8) = *(undefined4 *)(param_r5 + 0x624);
  *(undefined4 *)(param_r4 + 0xe8) = *(undefined4 *)(param_r5 + 0x628);
  *(undefined4 *)(param_r4 + 0xec) = *(undefined4 *)(param_r5 + 0x62c);
  *(undefined4 *)(param_r4 + 0xf0) = *(undefined4 *)(param_r5 + 0x630);
  *(undefined4 *)(param_r4 + 0xf4) = *(undefined4 *)(param_r5 + 0x634);
  *(float *)(param_r4 + 0x100) =
       (DAT_82a1cac4 - DAT_82a1cac0) * *(float *)(param_r5 + 0x263c) + DAT_82a1cac0;
  *(float *)(param_r4 + 0x104) =
       (DAT_82a1cac4 - DAT_82a1cac0) * *(float *)(param_r5 + 0x2640) + DAT_82a1cac0;
  *(undefined4 *)(param_r4 + 0x10c) = *(undefined4 *)(param_r5 + 0xc8);
  *(undefined4 *)(param_r4 + 0x110) = *(undefined4 *)(param_r5 + 0xcc);
  *(float *)(param_r4 + 0x114) =
       (DAT_82a1cabc - DAT_82a1cab8) * *(float *)(param_r5 + 0x2638) + DAT_82a1cab8;
  sum = (double)(*(float *)(param_r5 + 0x83c) + *(float *)(param_r5 + 0x104));
  height = (double)FUN_8266e300(param_r5 + 0xdf4);
  *(float *)(param_r4 + 0x11c) = (float)(sum - height);
  sum = (double)(*(float *)(param_r5 + 0x840) + *(float *)(param_r5 + 0x108));
  height = (double)FUN_8266e300(param_r5 + 0x19f8);
  *(float *)(param_r4 + 0x120) = (float)(sum - height);
  *(undefined4 *)(param_r4 + 0x124) = *(undefined4 *)(param_r5 + 0x100);
  *(undefined4 *)(param_r4 + 0x128) = *(undefined4 *)(param_r5 + 0x4a8);
  *(undefined4 *)(param_r4 + 0x12c) = *(undefined4 *)(param_r5 + 0x610);
  *(undefined4 *)(param_r4 + 0xe0) = *(undefined4 *)(param_r5 + 0x26b0);
  *(undefined4 *)(param_r4 + 0xfc) = *(undefined4 *)(param_r5 + 0x26b4);
  *(undefined4 *)(param_r4 + 0x108) = *(undefined4 *)(param_r5 + 0x26b8);
  level = *(uint *)(param_r5 + 0x26bc);
  if (2 < level) {
    level = 2;
  }
  *(uint *)(param_r4 + 0x154) = level;
  level = *(uint *)(param_r5 + 0x26c0);
  if (2 < level) {
    level = 2;
  }
  *(uint *)(param_r4 + 0x158) = level;
  *(undefined4 *)(param_r4 + 0x168) = *(undefined4 *)(param_r5 + 0x150);
  *(undefined4 *)(param_r4 + 0x16c) = *(undefined4 *)(param_r5 + 0x154);
  *(undefined4 *)(param_r4 + 0x170) = *(undefined4 *)(param_r5 + 0x158);
  *(undefined4 *)(param_r4 + 0x174) = *(undefined4 *)(param_r5 + 0x15c);
  *(undefined4 *)(param_r4 + 0x130) = *(undefined4 *)(param_r5 + 0xd0);
  *(undefined4 *)(param_r4 + 0x134) = *(undefined4 *)(param_r5 + 0xd4);
  scale = DAT_82001ac4;
  *(float *)(param_r4 + 0x138) = (*(float *)(param_r5 + 0xd8) * scale) * *(float *)(param_r3 + 0x104);
  *(float *)(param_r4 + 0x13c) = (*(float *)(param_r5 + 0xdc) * scale) * *(float *)(param_r3 + 0x104);
  *(undefined4 *)(param_r4 + 0x140) = *(undefined4 *)(param_r5 + 0xe0);
  *(undefined4 *)(param_r4 + 0x144) = *(undefined4 *)(param_r5 + 0xe4);
  *(undefined4 *)(param_r4 + 0x148) = *(undefined4 *)(param_r5 + 0xe8);
  *(float *)(param_r4 + 0x14c) = *(float *)(param_r5 + 0xec) * scale;
  *(float *)(param_r4 + 0x150) = *(float *)(param_r5 + 0xf0) * scale;
  return;
}
