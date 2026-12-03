# Figure 8: spin through the first impact, surrogate run_031 (model contact point) vs
# run_029 + STOPGAP vs superquadric n = 1000. One column per spinning case.
load "common.gp"
set terminal pngcairo size 1500,900 enhanced font "Sans,12" linewidth 1.5
set output "fig08_spin_run031_vs_sq.png"
set multiplot layout 2,4 title "Spin through the first impact: run\\_031 (black), run\\_029 + STOPGAP (grey dotted), SQ n = 1000 (orange, dashed)"
set key top left box opaque font ",10"
set lmargin 9
P(c,m) = S."ts_".c."_".m.".dat"
W(f) = sqrt(column(9)**2 + column(10)**2 + column(11)**2)
array C[4] = ["c03b_corner_tilt25", "c05a_spin_h002", "c05b_spin_h005", "c05c_spin_h010"]
array X0[4] = [13690, 4975, 9497, 13705]
do for [i=1:4] {
  set title C[i] noenhanced
  set xrange [X0[i]:X0[i]+40]
  set xlabel "time step"
  set ylabel "|ω| [rad/s]"
  plot P(C[i],"stopgap") u 1:(W(0)) w l ls 11 t "run_029+STOPGAP" noenhanced, \
       P(C[i],"surrogate")    u 1:(W(0)) w l ls 1 t "run_031" noenhanced, \
       P(C[i],"sq_n1000")  u 1:(W(0)) w l ls 9 t "SQ n=1000"
}
do for [i=1:4] {
  set title C[i]." : v_z" noenhanced
  set ylabel "v_z [m/s]"
  plot P(C[i],"stopgap") u 1:8 w l ls 11 notitle, P(C[i],"surrogate") u 1:8 w l ls 1 notitle, P(C[i],"sq_n1000") u 1:8 w l ls 9 notitle
}
unset multiplot
