"""Quasi-static 2D odd-mode C/C_air finite-volume, mm. Infinite planes, no adjacent copper, trapezoid approximated by mean width. Not a fabricator coupon."""
import numpy as np,scipy.sparse as sp
from scipy.sparse.linalg import spsolve
import json
def grid(*zones):
 return np.unique(np.concatenate([np.linspace(a,b,int(np.ceil((b-a)/h))+1)for a,b,h in zones if b>a]))
def calc(w,g,h,t,er,inner=False):
 base=g/2+.004445;end=base+w-.00889
 x=grid((0,base,.003),(base,end,.0028),(end,end+.17,.003),(end+.17,.85,.011),(max(.85,end+.17),3,.045))
 y=grid((0,h,.0025),(h,h+t,.0025),(h+t,h+t+.01524,.002),(h+t+.01524,.55,.008),(.55,1.4,.02),(1.4,3,.045))
 if inner:y=grid((0,h-.15,.018),(h-.15,h,.0025),(h,h+t,.002),(h+t,h+t+.1164,.0025))
 X,Y=np.meshgrid(x,y);M=np.arange(X.size).reshape(X.shape)
 xm,ym=np.meshgrid((x[:-1]+x[1:])/2,(y[:-1]+y[1:])/2)
 trace=(X>=base)&(X<=end)&(Y>=h)&(Y<=h+t)
 ground=(X==0)|(Y==0)
 if inner:ground|=Y==y[-1]
 fixed=trace|ground;free=M[~fixed];voltage=trace.astype(float).ravel()
 eps=np.where(ym<h,er,np.where(ym<h+np.where((xm>=base)&(xm<=end),t+.01524,.03048),3.8,1.0))
 if inner:eps=np.where(ym<h,er,4.16)
 def cap(eps):
  edges=[]
  for m,ratio,epsilon in [(M,np.diff(y)[:,None]/np.diff(x)[None,:],eps),(M.T,np.diff(x)[:,None]/np.diff(y)[None,:],eps.T)]:
   weight=epsilon*ratio/2;weight=np.pad(weight,((1,0),(0,0)))+np.pad(weight,((0,1),(0,0)))
   edges.append((m[:,:-1].flatten(),m[:,1:].flatten(),weight.flatten()))
  a,b,c=map(np.concatenate,zip(*edges))
  A=sp.coo_matrix((np.r_[c,c,-c,-c],(np.r_[a,b,a,b],np.r_[a,b,b,a])),shape=(M.size,M.size)).tocsr()
  q=voltage.copy();q[free]=spsolve(A[free,:][:,free],-(A@q)[free])
  return q@(A@q)*8.8541878128e-12
 c=cap(eps);air=cap(np.ones_like(eps))
 return round(2/299792458/np.sqrt(c*air),2)
if __name__=='__main__':
 rows=[]
 for w,g,h,t,er,i in [(.23,1.67,.1164,.035,4.16,False),(.23,1.67,.1164,.04064,4.16,False),(.18,.2,.1164,.035,4.16,False),(.18,.2,.1164,.04064,4.16,False),(.18,1.72,.1164,.035,4.16,False),(.20,1.70,.1164,.035,4.16,False),(.15,.218,1.265,.0152,4.6,True),(.15,.25,1.265,.0152,4.6,True)]:
  row=[w,g,h,t,er,i,calc(w,g,h,t,er,i)];rows.append(row);print(row,flush=True)
 open('field.json','w').write(json.dumps(rows))
