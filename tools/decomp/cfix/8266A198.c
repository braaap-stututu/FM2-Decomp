/* The driver assists' step, once per car update (param_f1 = the step's time). `wheel` points at a wheel's +0x8 (wheels
   0x3c0 apart from car+0x11d0): [0] spin, [3] time since the brake was last released, [4] brake command (0-1), [0x7a]
   slip ratio, [0xb9] ground contact, [0xbe] radius.
   ABS (on when the car has its own settings, +0xf60, or the brake pedal +0x11c1 is under a limit): a wheel locking past
   a slip limit that opens with the steering byte (+0x11c2), front and rear apart, has its brake released; a wheel off
   the ground has its command capped. Sets +0xf0c while it acts.
   Traction control (+0xf7c): from the driven wheels' slip ratio and slip angle, a throttle cut into +0xefc (0 none, 1
   all); with +0x11c8 = 1 it also takes spin off them.
   Ghidra read the four slip limits, written as floats at local_70, as byte arrays, and a vector through the same slot. */
void FUN_8266a198(int param_r3,double param_f1)
{
  int car;
  int i;
  int n;
  int k;
  int wh;
  bool abs_on;
  uint mode;
  int preset;
  float pedal;
  float steer;
  float front;
  float rear;
  float wait;
  float zerof;
  float force;
  float *wheel;
  double zero;
  double one;
  double hi;
  double lo;
  double grav;
  double brake;
  double inv;
  double dir;
  double sign;
  double ratio;
  double slip;
  double spin;
  double weight;
  double back;
  double target;
  double use;
  double onef;
  float lowlim;
  float highlim;
  float other;
  float cut;
  float avgspin;
  undefined1 side [16];
  undefined1 vel [16];
  undefined1 dot [16];
  float local_70 [4];
  int local_60 [4];

  pedal = (float)((double)(float)(uint)*(byte *)(param_r3 + 0x11c1) * (double)DAT_82002e5c);
  local_60[0] = *(int *)(param_r3 + 0xd50);
  local_60[1] = *(int *)(param_r3 + 0xd54);
  local_60[2] = *(int *)(param_r3 + 0xd58);
  local_60[3] = *(int *)(param_r3 + 0xd5c);
  wheel = (float *)(param_r3 + 0x11d8);
  i = 4;
  do {
    wheel[4] = pedal;
    wheel[3] = (float)((double)wheel[3] + param_f1);
    wheel = wheel + 0xf0;
    i = i + -1;
  } while (i != 0);
  car = FUN_82668628(param_r3);
  abs_on = false;
  if ((*(int *)(car + 0xf60) != 0) ||
     ((float)((double)(float)(uint)*(byte *)(car + 0x11c1) * (double)DAT_82002e5c) < DAT_82a1c970)) {
    abs_on = true;
  }
  *(undefined4 *)(car + 0xf0c) = 0;
  zero = *(double *)0x82001e50;
  one = *(double *)0x82001bb8;
  zerof = DAT_8200127c;
  if (abs_on) {
    if (*(int *)(car + 0xf10) == 0) {
      steer = ABS((float)(int)*(char *)(car + 0x11c2)) * DAT_82029338;
      if (*(int *)(car + 0xf60) == 0) {
        front = (DAT_82a1c97c - DAT_82a1c978) * steer + DAT_82a1c978;
        rear = (DAT_82a1c984 - DAT_82a1c980) * steer + DAT_82a1c980;
        wait = DAT_82a1c974;
      }
      else {
        front = (*(float *)(car + 0xf6c) - *(float *)(car + 0xf68)) * steer + *(float *)(car + 0xf68);
        rear = (*(float *)(car + 0xf74) - *(float *)(car + 0xf70)) * steer + *(float *)(car + 0xf70);
        wait = *(float *)(car + 0xf78);
      }
    }
    else {
      front = *(float *)(car + 0xf64);
      rear = front;
      wait = DAT_82a1c96c;
    }
    local_70[0] = front;
    local_70[1] = front;
    local_70[2] = rear;
    local_70[3] = rear;
    hi = one;
    lo = zero;
    grav = (double)DAT_82001f6c;
    wheel = (float *)(car + 0x11d8);
    i = 0;
    do {
      if (wheel[3] < wait) {
        wheel[4] = zerof;
        *(undefined4 *)(car + 0xf0c) = 1;
      }
      else {
        brake = (double)wheel[4];
        if ((double)zerof < brake) {
          if (((local_70[i] < wheel[0x7a]) && (*wheel <= zerof)) ||
             ((wheel[0x7a] < -local_70[i]) && (zerof <= *wheel))) {
            wheel[4] = zerof;
            wheel[3] = zerof;
            *(undefined4 *)(car + 0xf0c) = 1;
          }
          else if (*(char *)(wheel + 0xb9) == '\0') {
            force = ((wheel[0xce] * wheel[0xbe]) * wheel[0xbe]) * (*(float *)(car + 0xe0) * DAT_82122e18);
            back = *(double *)0x82001e60;
            if ((float)(grav - (double)force) < 0.0) {
              back = (double)force;
            }
            use = (double)(((*(float *)(*(int *)(wheel + 0xea) + 0xb64) + wheel[0xcd]) * DAT_821223cc) / (float)back);
            if ((float)(use - brake) < 0.0) {
              brake = use;
            }
            if (0.0 <= (float)(brake - hi)) {
              brake = hi;
            }
            if ((float)(brake - lo) < 0.0) {
              brake = lo;
            }
            wheel[4] = (float)brake;
            wheel[3] = zerof;
            *(undefined4 *)(car + 0xf0c) = 1;
          }
        }
      }
      wheel = wheel + 0xf0;
      i = i + 1;
    } while (i != 4);
  }
  *(float *)(car + 0xefc) = zerof;
  if ((*(int *)(car + 0xfdc) == 0) && (*(int *)(car + 0xf7c) != 0)) {
    mode = *(uint *)(car + 0xd4c);
    n = 4;
    if (mode != 2) {
      n = 2;
    }
    onef = (double)DAT_820014b8;
    inv = (double)(float)(onef / (double)(float)n);
    dir = (double)DAT_82001b10;
    if (*(int *)(car + 0xc64) != 0) {
      dir = onef;
    }
    vel = *(undefined1 (*) [16])(car + 0x50U & 0xfffffff0);
    side = *(undefined1 (*) [16])(car + 0x40U & 0xfffffff0);
    dot = vmsum3fp128(vel,side);
    sign = -(double)(float)((double)(float)dot._0_4_ * dir);
    if (0.0 <= -sign) {
      sign = zero;
    }
    local_70[0] = (float)(sign * dir);
    local_70[1] = local_70[0];
    local_70[2] = local_70[0];
    local_70[3] = local_70[0];
    dot = lvlx(0,*(undefined1 (*) [16])local_70);
    dot = vspltw128(dot,0);
    dot = vectorMultiplyAddFloatingPoint(side,dot,vel);
    dot = vmsum3fp128(dot,dot);
    preset = *(int *)(car + 0xf10);
    ratio = onef;
    if (preset == 0) {
      ratio = (double)*(float *)(car + 0xf80);
    }
    if ((DAT_82a1c914 * DAT_82a1c914) * DAT_82122e58 < (float)dot._0_4_) {
      ratio = (double)*(float *)(car + 0xf84);
    }
    slip = (double)zerof;
    weight = (double)zerof;
    spin = (double)zerof;
    k = 0;
    do {
      wh = local_60[k];
      slip = (double)(float)((double)*(float *)(wh + 0x208) + slip);
      weight = (double)(float)((double)*(float *)(wh + 0x290) + weight);
      back = zero;
      if (-(float)((double)*(float *)(wh + 0x1f0) * dir) < 0.0) {
        back = (double)(float)((double)*(float *)(wh + 0x1f0) * dir);
      }
      spin = (double)(float)(back + spin);
      k = k + 1;
    } while (k != n);
    avgspin = (float)(spin * inv);
    target = onef;
    if (mode == 0) {
      target = (double)DAT_82a1c964;
      if (preset == 0) {
        target = (double)DAT_82a1c958;
      }
    }
    else if (mode == 1) {
      target = (double)DAT_82a1c960;
      if (preset == 0) {
        target = (double)DAT_82a1c954;
      }
    }
    else if (mode == 2) {
      target = (double)DAT_82a1c968;
      if (preset == 0) {
        target = (double)DAT_82a1c95c;
      }
    }
    hi = one;
    lo = zero;
    slip = ABS((double)(float)(slip * inv));
    use = target;
    if ((float)(slip - hi) < 0.0) {
      use = (double)(float)((double)((float)(slip - lo) / (float)(hi - lo)) * (double)(float)(target - onef) + onef);
    }
    if ((float)(lo - slip) < 0.0) {
      back = use;
    }
    else {
      back = one;
    }
    lowlim = (float)(back * ratio);
    other = lowlim + DAT_82a1c918;
    highlim = lowlim;
    if (lowlim - other < 0.0) {
      highlim = other;
    }
    else {
      lowlim = other;
    }
    back = one;
    if (avgspin - highlim < 0.0) {
      back = (double)((avgspin - lowlim) / (highlim - lowlim));
    }
    if (0.0 <= lowlim - avgspin) {
      back = zero;
    }
    *(float *)(car + 0xefc) = (float)back;
    if ((*(int *)(car + 0x11c8) == 1) && (*(float *)(car + 0xf80) < avgspin)) {
      back = (double)(*(float *)(car + 0xf80) / avgspin);
      if (0.0 <= (float)(back - hi)) {
        back = hi;
      }
      if ((float)(back - lo) < 0.0) {
        back = lo;
      }
      cut = (float)((double)(float)(onef - back) * (double)(float)(weight * inv));
      k = 0;
      do {
        wheel = (float *)local_60[k];
        wheel[2] = wheel[2] + wheel[0xc1] * cut;
        k = k + 1;
      } while (k != n);
      FUN_826669b0(car);
    }
  }
  return;
}
