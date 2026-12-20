# SPDX-License-Identifier: GPL-2.0-or-later
"""Emit a register traffic model for elden_returns_arm64.S (not a frame benchmark)."""
def emit(n,m,optimized):
 R=[3,5,12,13,14,15][:m]
 print('declare void @target(ptr)\ndeclare void @bbr_unwound(ptr)\ndefine hidden void @caller(ptr noalias %s) nounwind null_pointer_is_valid {')
 for i in R:
  print(f'%p{i}=getelementptr i64,ptr %s,i64 {4+i}\n%a0_{i}=load i64,ptr %p{i},align 8')
 for k in range(n):
  print(f'call void @target(ptr %s)\n%ret{k}=getelementptr i64,ptr %s,i64 3\n%rip{k}=load i64,ptr %ret{k}\n%ok{k}=icmp eq i64 %rip{k},33\nbr i1 %ok{k},label %next{k},label %other, !prof !0\nnext{k}:')
  for i in R:
   if not optimized:print(f'%t{k}_{i}=load i64,ptr %p{i},align 8')
   print(f'%a{k+1}_{i}=add i64 %{"a" if optimized else "t"}{k}_{i},{i}\nstore i64 %a{k+1}_{i},ptr %p{i},align 8')
 print('ret void\nother:\nmusttail call void @bbr_unwound(ptr %s)\nret void\n}\n!0 = !{!"branch_weights", i32 2000, i32 1}')

if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("calls", type=int, choices=[1, 2, 4, 8, 16])
    parser.add_argument("live", type=int, choices=[1, 3, 6])
    parser.add_argument("--preserve", action="store_true")
    args = parser.parse_args()
    emit(args.calls, args.live, args.preserve)
