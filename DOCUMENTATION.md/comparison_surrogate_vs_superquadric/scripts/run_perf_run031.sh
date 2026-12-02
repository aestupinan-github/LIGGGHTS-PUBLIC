#!/bin/bash
# warm-run timing, baseline (run_029 + stopgap) vs run_031, same inputs, 1 core, 5 repeats
W=/tmp/opencode/perf31
export OMP_NUM_THREADS=1 MKL_NUM_THREADS=1
NEW=/home/su_estupinan@private.list.lu/SpaceLights/LIGGGHTS-PUBLIC/build/liggghts
NEWSS=/home/su_estupinan@private.list.lu/SpaceLights/LIGGGHTS-PUBLIC/SS_models
OLD=/tmp/opencode/baseline/liggghts; OLDSS=/tmp/opencode/baseline/SS_models_run029
echo "# case model rep run loop_s wallfix_s   (run 1 = cold, 2 = warm)"
for rep in 1 2 3 4 5; do
 for c in test_03_cube_1cm_corner test_03b_cube_1cm_corner_tilt25 test_04_cube_1cm_edge test_05c_cube_1cm_spin_h010; do
  for m in run029_stopgap run031; do
   B=$NEW; S=$NEWSS; [ $m = run029_stopgap ] && { B=$OLD; S=$OLDSS; }
   L=$W/$c/${m}_$rep.log
   ( cd $W/$c && SS_MODELS_DIR=$S taskset -c 2 $B -in in > $L 2>&1 )
   paste <(grep "^Loop time" $L | awk '{print $4}') <(grep "^Fix wall wall/gran time" $L | awk '{print $7}') | awk -v c=$c -v m=$m -v r=$rep '{print c, m, r, NR, $0}'
  done
 done
done
