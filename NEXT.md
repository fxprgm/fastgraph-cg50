# What's next

Features chosen from the graph apps of the TI-Nspire CX II and the HP Prime.

**Done:** the menus, trace, points of interest, analysis (root, min/max, intersection,
inflection, slope, area) and the zooms. Tested on a computer and in an emulator; still to try on
a real calculator, where the README's speed table should be measured again (the plot code is
unchanged).

**Next**

1. Sliders: parameters in expressions (`a*sin(b*x+c)`) changed with the arrows while the graph
   redraws, and animated. (Letters need the ALPHA layer in the editor.)
2. Richer expressions: `Y1` inside another equation, derivatives as curves (the exact ones of
   `expr_eval_jet`), a limited domain, families such as `{1,2,3}*x^2`.
3. A table beside the graph, linked to the trace cursor.
4. The tangent line at the cursor, with its equation.

**Later**

5. Parametric and polar curves.
6. Implicit graphs and inequalities (`x^2+y^2=9`), drawn coarsely first and then refined.
7. Slope fields (`y'=f(x,y)`) with a solution from a chosen point.

Left out: 3D, geometry, statistics plots, conic analysis, sequences.
