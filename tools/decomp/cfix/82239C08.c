
int FUN_82239c08(int param_r3)

{
  int iVar1;
  
  iVar1 = 0;
  if (*(int *)(param_r3 + 0x78) != 0) {
    iVar1 = 1;
  }
  if (*(int *)(param_r3 + 0xc0) == 0) {
    return iVar1;
  }
  return iVar1 + 1;
}

