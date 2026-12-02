import math
W='/tmp/opencode/acc'
D='/home/su_estupinan@private.list.lu/SpaceLights/LIGGGHTS-PUBLIC/DOCUMENTATION.md/comparison_surrogate_vs_superquadric/data'
def load(f):
    rows=[]
    for l in open(f):
        p=l.split()
        if len(p)==14 and p[0].isdigit():
            try: rows.append([int(p[0])]+[float(x) for x in p[1:]])
            except: pass
    return rows
def impacts(r):
    E0=r[0][13]; on=[i for i in range(1,len(r)) if abs(r[i][13]-r[i-1][13])>1e-11*abs(E0)]
    b=[]
    for i in on:
        if b and i-b[-1][1]<=3: b[-1][1]=i
        else: b.append([i,i])
    return b
def first(r):
    i0,i1=impacts(r)[0]; pre=r[i0-2]; post=r[min(i1+1,len(r)-1)]
    return dict(onset=r[i0][0], n=i1-i0+1, vz=post[6], w=post[7:10], loss=(pre[13]-post[13])/pre[13]*100)
sq={}
for l in open(D+'/first_impact_summary.dat'):
    p=l.split()
    if len(p)>=19 and p[1] in ('sq_n1000','surrogate'):
        sq[(p[0],p[1])]=dict(onset=int(p[4]),n=int(p[5]),vz=float(p[8]),w=[float(p[9]),float(p[10]),float(p[11])],loss=float(p[16]))
cases=[('c03_corner','test_03_cube_1cm_corner'),('c03b_corner_tilt25','test_03b_cube_1cm_corner_tilt25'),('c04_edge','test_04_cube_1cm_edge'),
       ('c05a_spin_h002','test_05a_cube_1cm_spin_h002'),('c05b_spin_h005','test_05b_cube_1cm_spin_h005'),('c05c_spin_h010','test_05c_cube_1cm_spin_h010')]
out=open('/tmp/opencode/acc/run031_vs_sq.dat','w')
out.write('# first impact: case model onset n_steps vz_post wx wy wz wmag etot_loss_pct\n')
print('%-20s %-14s %6s %3s %9s %28s %8s %6s   %s'%('case','model','onset','n','vz_post','omega (wx,wy,wz)','|w|','loss%','vs SQ: |dw|/|w_sq|, angle'))
for short,c in cases:
    new=first(load(f'{W}/{c}/new/out.log')); base=first(load(f'{W}/{c}/base/out.log')); s=sq[(short,'sq_n1000')]
    for name,m in (('run029+STOPGAP',base),('run031',new),('SQ n=1000',s)):
        wm=math.sqrt(sum(x*x for x in m['w']))
        dev=''
        if name!='SQ n=1000':
            ws=s['w']; wsm=math.sqrt(sum(x*x for x in ws))
            if wsm>1e-6:
                dw=math.sqrt(sum((a-b)**2 for a,b in zip(m['w'],ws)))/wsm*100
                ang=math.degrees(math.acos(max(-1,min(1,sum(a*b for a,b in zip(m['w'],ws))/(wm*wsm)))))
                dev='%.2f %%, %.2f deg'%(dw,ang)
        print('%-20s %-14s %6d %3d %9.5f   (%7.2f,%7.2f,%7.2f) %8.2f %6.2f   %s'%(short,name,m['onset'],m['n'],m['vz'],*m['w'],wm,m['loss'],dev))
        out.write('%s %s %d %d %.6f %.4f %.4f %.4f %.4f %.3f\n'%(short,name.replace(' ','_'),m['onset'],m['n'],m['vz'],*m['w'],wm,m['loss']))
    print()
