// All GLSL. COMMON is prepended to every stage.
#pragma once

static const char* COMMON = R"(#version 450
#define PI 3.14159265
layout(std140, binding=0) uniform Frame {
  mat4 uVP, uInvVP, uPrevVP, uVMVP, uInvVMVP, uSunVP, uDynVP, uView;
  vec4 uCam;      // xyz, time
  vec4 uSunDir;   // toward the sun, w = frame index
  vec4 uSunCol;   // rgb, w = fog density scale
  vec4 uRes;      // w, h, 1/w, 1/h
  vec4 uJit;      // jitter ndc xy, prev jitter ndc zw
  vec4 uGiLo, uGiSize; // volume origin / extent
  vec4 uLightPos[24];  // xyz, radius
  vec4 uLightCol[24];
  vec4 uProbe[4];      // reflection probe positions
  vec4 uMisc;     // light count, blur scale, light effects 0/1
};
float sat(float x){return clamp(x,0.,1.);} vec3 sat(vec3 x){return clamp(x,0.,1.);}
float hash1(vec2 p){vec3 q=fract(vec3(p.xyx)*.1031);q+=dot(q,q.yzx+33.33);return fract((q.x+q.y)*q.z);}
vec2 hash2(vec2 p){vec3 q=fract(vec3(p.xyx)*vec3(.1031,.1030,.0973));q+=dot(q,q.yzx+33.33);return fract((q.xx+q.yz)*q.zy);}
vec2 octE(vec3 n){n/=abs(n.x)+abs(n.y)+abs(n.z);vec2 o=n.z>=0.?n.xy:(1.-abs(n.yx))*vec2(n.x>=0.?1.:-1.,n.y>=0.?1.:-1.);return o*.5+.5;}
vec3 octD(vec2 e){e=e*2.-1.;vec3 n=vec3(e,1.-abs(e.x)-abs(e.y));float t=max(-n.z,0.);n.x+=n.x>=0.?-t:t;n.y+=n.y>=0.?-t:t;return normalize(n);}
// The compact colour buffers round down; this spreads the loss so the average stays right.
vec3 even(vec3 c,float r){return c+exp2(floor(log2(max(c,vec3(1e-5)))))*r*vec3(1./64.,1./64.,1./32.);}
float ign(vec2 p){return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));}
vec2 dirUV(vec3 d){return vec2(atan(d.x,-d.z)/(2.*PI)+.5, acos(clamp(d.y,-1.,1.))/PI);}
)";

static const char* FULL_VS = R"(
out vec2 uv; void main(){ uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2); gl_Position=vec4(uv*2.-1.,0,1); })";

// ---------------------------------------------------------------- procedural material layers
static const char* TEX_FS = R"(
in vec2 uv; layout(location=0) out vec4 oA; layout(location=1) out vec4 oB;
uniform int uLayer; uniform float uTile, uAmp;
float h2(ivec2 p,int per,int s){p=(p%per+per)%per;return hash1(vec2(p)+float(s)*17.13+.5);}
float vn(vec2 p,int per,int s){ivec2 i=ivec2(floor(p));vec2 f=fract(p);f=f*f*f*(f*(f*6.-15.)+10.);
  return mix(mix(h2(i,per,s),h2(i+ivec2(1,0),per,s),f.x),mix(h2(i+ivec2(0,1),per,s),h2(i+ivec2(1,1),per,s),f.x),f.y);}
float fbm(vec2 u,int per,int oct,int s){float a=.5,r=0.;for(int i=0;i<oct;i++){r+=a*vn(u*float(per),per,s+i);per*=2;a*=.5;}return r/(1.-pow(.5,float(oct)));}
float ridge(vec2 u,int per,int oct,int s){float a=.5,r=0.;for(int i=0;i<oct;i++){r+=a*(1.-abs(vn(u*float(per),per,s+i)*2.-1.));per*=2;a*=.5;}return r/(1.-pow(.5,float(oct)));}
vec4 voro(vec2 p,int per,int s){ivec2 b=ivec2(floor(p));vec2 f=fract(p);float d1=9.,d2=9.;vec2 id=vec2(0);
  for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){ivec2 g=ivec2(x,y);vec2 o=vec2(h2(b+g,per,s),h2(b+g,per,s+9));float d=length(vec2(g)+o*.8+.1-f);
  if(d<d1){d2=d1;d1=d;id=vec2(h2(b+g,per,s+3),h2(b+g,per,s+5));}else if(d<d2)d2=d;}return vec4(d1,d2,id);}
// rounded brick: returns edge distance profile and cell id
vec4 brick(vec2 p,ivec2 n,float off,vec2 gap,float jit,int s){vec2 q=p*vec2(n);float row=floor(q.y);float r=h2(ivec2(int(row),3),n.y,s);
  q.x+=off*mod(row,2.)+(r-.5)*jit;ivec2 id=ivec2(floor(q));id.x=(id.x%n.x+n.x)%n.x;vec2 f=fract(q);vec2 e=min(f,1.-f)/vec2(n);
  float w=smoothstep(0.,gap.x,e.x)*smoothstep(0.,gap.y,e.y);return vec4(w,f,hash1(vec2(id)+float(s)*3.7));}
void surf(vec2 u,out vec3 c,out float h,out float r){
  c=vec3(.8);h=.5;r=.8;float n=fbm(u,4,6,1),n2=fbm(u,16,4,20);
  if(uLayer==0){ // stucco: hand-trowelled folds
    vec2 w=vec2(fbm(u,3,4,40),fbm(u,3,4,50));float f=ridge(u+w*.35,3,5,60);float g=ridge(u.yx+w.yx*.5,5,4,70);
    h=f*.65+g*.25+n2*.10;c=vec3(.80+.13*(n-.5)*2.);c*=.93+.14*(h-.5);r=.86;}
  else if(uLayer==1){ // ashlar blocks
    vec4 b=brick(u+vec2(0,(fbm(u,6,2,4)-.5)*.004),ivec2(4,6),.5,vec2(.012),.4,2);
    h=b.x*(.65+.2*b.w)+n2*.18+n*.1;c=mix(vec3(.42,.36,.28),vec3(.80,.72,.58)*(.78+.3*b.w)*(.8+.35*n),b.x);r=.9;}
  else if(uLayer==2){ // setts in staggered rows, strongly domed
    vec4 b=brick(u,ivec2(7,11),.5,vec2(.036,.032),.5,5);vec2 f=b.yz*2.-1.;float dome=(1.-pow(abs(f.x),2.6))*(1.-pow(abs(f.y),2.4));
    h=dome*(.8+.2*b.w)+n2*.07;float tone=.55+.55*b.w;vec3 warm=mix(vec3(.50,.46,.41),vec3(.60,.52,.41),fract(b.w*7.3));
    if(fract(b.w*23.7)>.95)warm=vec3(.66,.44,.31);
    c=mix(vec3(.25,.21,.17),warm*tone*(.80+.4*n2)*1.30,smoothstep(.06,.4,dome));r=mix(.95,.62,smoothstep(.1,.7,dome));}
  else if(uLayer==3){ // large sawn paving slabs
    vec4 b=brick(u,ivec2(4,8),.5,vec2(.006),.6,7);h=b.x*(.7+.12*b.w)+n2*.1*b.x+.05*n;
    c=mix(vec3(.25,.21,.17),vec3(.60,.53,.46)*(.72+.42*b.w)*(.75+.45*n),b.x);r=.66+.2*n2;}
  else if(uLayer==4){float p=smoothstep(.80,.92,vn(u*48.,48,8));h=n*.5+n2*.35-p*.12;c=vec3(.62,.58,.51)*(.72+.35*n+.16*n2)*(1.-p*.10);r=.9;}
  else if(uLayer==5||uLayer==6){ // boards
    int bn=uLayer==5?5:6;vec2 q=u*float(bn);float id=floor(q.x);float f=fract(q.x);float gap=smoothstep(0.,.05,min(f,1.-f));
    float g=fbm(vec2(u.x*6.+h2(ivec2(int(id),0),bn,3)*3.,u.y*.5+id*.37),8,5,30);float gr=ridge(vec2(u.x*3.,u.y*.25+id*.31),12,3,33);
    h=gap*(.7+.1*h2(ivec2(int(id),1),bn,4))+gr*.22;c=mix(vec3(.36,.25,.16),vec3(.70,.52,.34),g)*(.7+.5*h2(ivec2(int(id),2),bn,6))*(.25+.75*gap);r=.78;}
  else if(uLayer==7){ // half-round clay tiles
    vec2 q=u*vec2(8.,6.);float row=floor(q.y);float f=fract(q.x);float id=h2(ivec2(int(floor(q.x)),int(row)),24,2);
    h=sqrt(max(0.,1.-pow(f*2.-1.,2.)))*.7+(1.-fract(q.y))*.3;c=mix(vec3(.55,.27,.15),vec3(.85,.52,.33),id)*(.6+.5*n)*(.45+.55*h);r=.88;}
  else if(uLayer==8){float s=smoothstep(.60,.72,n)*smoothstep(.45,.6,n2);h=.6-s*.2+n2*.04;c=mix(vec3(.86+.1*n),vec3(.32,.19,.11),s);r=mix(.45+.2*n,.92,s);}
  else if(uLayer==9){ // phosphate steel with smudges and hairline scratches
    float sm=fbm(u,3,5,80);float sc=smoothstep(.93,.99,ridge(vec2(u.x*2.+u.y*.6,u.y*.6),14,2,81))*smoothstep(.45,.7,n);
    h=n2*.10+sc*-.1;c=vec3(.36,.37,.39)*(.55+.75*sm)+sc*.18;r=mix(.30,.62,smoothstep(.3,.75,sm))-sc*.1;}
  else if(uLayer==10){ // ribbed knit
    vec2 q=u*vec2(6.,10.);float rib=abs(sin(q.x*PI));float st=abs(fract(q.y+abs(fract(q.x)-.5)*.9)-.5)*2.;h=rib*.7+st*.3;c=vec3(.66)*(.72+.3*h);r=.97;}
  else if(uLayer==11){vec2 q=u*32.;float w=max(abs(sin(q.x*PI))*step(.5,fract((floor(q.x)+floor(q.y))*.5)),abs(sin(q.y*PI)));h=w*.6+n*.4;c=vec3(.82)*(.72+.2*w+.18*n);r=.95;}
  else if(uLayer==12){float f=fract(u.y*9.);h=pow(sin(f*PI),.6)*.9+n2*.03;float ru=smoothstep(.62,.75,n);c=mix(vec3(.72),vec3(.40,.26,.17),ru*.6)*(.35+.65*smoothstep(0.,.16,min(f,1.-f)))*(.8+.35*n);r=.55+.3*ru;}
  else if(uLayer==13){ // encaustic star tiles
    vec2 q=u*4.;ivec2 id=ivec2(floor(q));vec2 f=fract(q)-.5;float e=smoothstep(.5,.485,max(abs(f.x),abs(f.y)));float a=atan(f.y,f.x),d=length(f);
    float star=d*(1.+.28*cos(a*8.));vec3 cream=vec3(.80,.74,.62),red=vec3(.72,.27,.17),blue=vec3(.20,.24,.29);bool odd=((id.x+id.y)&1)==1;
    c=cream;if(odd){if(star<.37)c=blue;if(d<.215)c=cream;if(d<.15)c=red;if(d<.06)c=cream;}else{float o=max(max(abs(f.x),abs(f.y)),(abs(f.x)+abs(f.y))*.72);if(o<.36)c=red;if(o<.20)c=mix(red,cream,.35);}
    vec2 k=.5-abs(f);if(k.x+k.y<.17)c=blue;c*=(.72+.4*n)*(.9+.2*h2(id,4,9));c=mix(vec3(.30,.25,.2),c,e);h=e*.8+n2*.05;r=mix(.9,.26+.3*n,e);}
  else if(uLayer==14){vec4 v=voro(u*7.,7,4);h=(1.-v.x)*.7+n2*.3;c=mix(vec3(.45,.36,.28),vec3(.78,.62,.48),v.z)*(.6+.5*n);if(v.w>.72)c=vec3(.66,.32,.2)*(.7+.4*n);c*=.45+.55*smoothstep(0.,.18,v.y-v.x);r=.95;}
  else if(uLayer==15){float f=fract(u.y*8.);h=1.-f;c=vec3(.86)*(.18+.82*smoothstep(0.,.35,1.-f))*(.75+.4*n);r=.75;}
  else if(uLayer==16){h=n*.6+n2*.4;c=mix(vec3(.36,.34,.18),vec3(.55,.46,.31),n);r=1.;}
  else if(uLayer==17){vec2 q=u*40.;float w=abs(sin(q.x*PI)*sin(q.y*PI));h=w*.35+n*.65;c=vec3(.80)*(.65+.25*w+.25*n);r=.98;}
  else if(uLayer==18){float v=1.-smoothstep(0.,.03,abs(u.x-.5));h=v;c=vec3(.75+.25*n+.12*v);r=.62;}
  else if(uLayer==19||uLayer==21){ // panel lines
    ivec2 g=uLayer==19?ivec2(2,3):ivec2(5,4);vec4 b=brick(u,g,.5,uLayer==19?vec2(.010):vec2(.007),.7,11);h=b.x*.8+n2*.03;
    c=vec3(.86)*(.80+.16*b.w)*(.82+.25*n);c*=mix(.32,1.,b.x);float ch=smoothstep(.66,.74,n2)*smoothstep(.5,.65,n);c=mix(c,vec3(.30,.28,.26),ch*.7);r=mix(.8,.42+.25*n,b.x);}
  else {h=n*.5+n2*.1;c=vec3(.86+.12*(n-.5));r=.8;}
}
void main(){vec3 c,t;float h,hx,hy,r,q;surf(uv,c,h,r);vec2 e=vec2(1./1024.,0);surf(uv+e.xy,t,hx,q);surf(uv+e.yx,t,hy,q);
  vec3 n=normalize(vec3(-(hx-h)*uAmp/(e.x*uTile),-(hy-h)*uAmp/(e.x*uTile),1.));
  oA=vec4(pow(sat(c),vec3(1.)),h);oB=vec4(n.xy*.5+.5,r,sat(.45+.75*h));})";

static const char* NOISE_FS = R"(
in vec2 uv; out vec4 o;
float h2(ivec2 p,int per,int s){p=(p%per+per)%per;return hash1(vec2(p)+float(s)*17.13+.5);}
float vn(vec2 p,int per,int s){ivec2 i=ivec2(floor(p));vec2 f=fract(p);f=f*f*(3.-2.*f);return mix(mix(h2(i,per,s),h2(i+ivec2(1,0),per,s),f.x),mix(h2(i+ivec2(0,1),per,s),h2(i+ivec2(1,1),per,s),f.x),f.y);}
float fbm(vec2 u,int per,int oct,int s){float a=.5,r=0.;for(int i=0;i<oct;i++){r+=a*vn(u*float(per),per,s+i);per*=2;a*=.5;}return r/(1.-pow(.5,float(oct)));}
void main(){float cr=1.;for(int i=0;i<3;i++){float v=vn((uv+fbm(uv,4,4,90+i)*.12)*float(5<<i),5<<i,100+i);cr=min(cr,abs(v-.5)*float(3+i));}
 o=vec4(smoothstep(.2,.8,fbm(uv,4,7,1)),fbm(uv,8,6,30),sat(cr*2.),vn(uv*256.,256,60));})";

static const char* SKY_FS = R"(
in vec2 uv; out vec4 o; layout(binding=0) uniform sampler2D tNoise; uniform vec4 uZen,uHor; // uZen.w = clouds
float cl(vec2 p){float a=0.,w=.5;for(int i=0;i<6;i++){a+=w*texture(tNoise,p).y;p=p*2.03+.137;w*=.5;}return a;}
void main(){float phi=(uv.x-.5)*2.*PI,th=uv.y*PI;vec3 d=vec3(sin(phi)*sin(th),cos(th),-cos(phi)*sin(th));
 vec3 s=uSunDir.xyz;float mu=dot(d,s),y=max(d.y,0.);
 vec3 zen=uZen.rgb,hor=uHor.rgb,glow=uSunCol.rgb/vec3(13.6,9.,4.6);float lo=.62-uZen.w*.3;vec3 c=mix(hor,zen,pow(sat(y*1.55),.5));
 float g=pow(sat(mu*.5+.5),6.);c+=glow*vec3(1.,.60,.30)*g*.75*exp(-y*2.2);c+=glow*vec3(1.,.74,.42)*pow(sat(mu),40.)*1.8;
 if(d.y>.015){vec2 p=d.xz/(d.y+.16)*.10;float w=cl(p*.55+.31);float n=cl(p*vec2(1.,1.5)+w*.35);float a=smoothstep(lo,lo+.19,n)*smoothstep(.015,.14,d.y);
  float lit=sat((cl(p*vec2(1.,1.5)+w*.35+normalize(s.xz)*.018)-n)*-7.+.55);
  vec3 cc=mix(vec3(.33,.32,.36),vec3(1.10,.90,.66)*glow,lit)+glow*vec3(1.6,.95,.45)*pow(sat(mu),7.)*(1.-a*.5);c=mix(c,cc,a*.86);}
 if(d.y<0.)c=mix(hor*.8,vec3(.20,.17,.13),sat(-d.y*6.));
 o=vec4(c,1);})";

// ---------------------------------------------------------------- geometry
static const char* GEO_VS = R"(
layout(location=0) in vec3 aP; layout(location=1) in vec4 aN; layout(location=2) in vec2 aUV; layout(location=3) in vec4 aC; layout(location=4) in vec4 aM;
layout(binding=13) uniform samplerBuffer tBones; mat4 bone(int i){i*=4;return mat4(texelFetch(tBones,i),texelFetch(tBones,i+1),texelFetch(tBones,i+2),texelFetch(tBones,i+3));}
uniform mat4 uMVP; uniform int uBase, uStride;
out vec3 vW; out vec3 vN; out vec2 vUV; out vec4 vC; flat out uint vMat; out float vWear; out vec3 vL;
void main(){ mat4 m=bone(uBase+int(aM.y+.5)+gl_InstanceID*uStride); vec4 w=m*vec4(aP,1);
 if(aC.a>0.){float t=uCam.w;w.xyz+=aC.a*vec3(sin(t*1.3+w.x*.9+w.y)+.4*sin(t*4.1+w.z*2.),.3*sin(t*2.3+w.x*1.7),cos(t*1.1+w.z*.8+w.y))*.10;}
 vW=w.xyz; vN=mat3(m)*aN.xyz; vUV=aUV; vC=vec4(pow(aC.rgb,vec3(2.2)),aC.a); vMat=uint(aM.x+.5); vWear=aM.z/255.; vL=aP; gl_Position=uMVP*w; })";

static const char* DEPTH_FS = R"(
in vec2 vUV; flat in uint vMat; layout(binding=4) uniform sampler2D tSign;
void main(){ if(vMat==22u && texture(tSign,vUV).a<.5) discard; if(vMat==23u) discard; })";

static const char* GBUF_FS = R"(
in vec3 vW; in vec3 vN; in vec2 vUV; in vec4 vC; flat in uint vMat; in float vWear; in vec3 vL;
layout(binding=0) uniform sampler2DArray tA; layout(binding=1) uniform sampler2DArray tB; layout(binding=2) uniform sampler2D tNoise; layout(binding=4) uniform sampler2D tSign;
uniform vec4 uMatP[32]; // 1/tile, metal, roughness scale, normal strength
uniform float uFlash;
layout(location=0) out vec4 oAlb; layout(location=1) out vec4 oNrm;
mat3 cot(vec3 N,vec3 p,vec2 uv){vec3 a=dFdx(p),b=dFdy(p);vec2 c=dFdx(uv),d=dFdy(uv);vec3 x=cross(b,N),y=cross(N,a);vec3 T=x*c.x+y*d.x,B=x*c.y+y*d.y;float m=inversesqrt(max(max(dot(T,T),dot(B,B)),1e-20));return mat3(T*m,B*m,N);}
float peelF(vec2 p){vec4 a=texture(tNoise,p*.085);vec4 b=texture(tNoise,p*.41+.3);return a.x*.62+b.x*.30+b.y*.10;}
void main(){
 vec3 N=normalize(vN); if(!gl_FrontFacing) N=-N; uint m=vMat; vec4 P=uMatP[m];
 float metal=P.y, rough=.8, flag=0.; vec3 alb=vC.rgb; vec3 n=N; float ao=1.;
 if(m<22u){
  vec2 uv=vUV*P.x; bool ground=(m==2u||m==3u); 
  if(ground) uv=vW.xz*P.x;
  vec4 A=texture(tA,vec3(uv,m)); vec4 B=texture(tB,vec3(uv,m));
  vec3 a=pow(A.rgb,vec3(2.2)); rough=B.z*P.z; ao=B.w; vec2 nm=(B.xy*2.-1.)*P.w;
  if(m==0u){ // plaster: big stains, peeled patches showing the render coat beneath
   vec2 w=abs(N.x)>.6?vW.zy:abs(N.y)>.6?vW.xz:vW.xy; w+=vec2(vC.r*37.,vC.g*19.);
   float e=.035; float f=peelF(w), fx=f, fy=f; if(uMisc.z==0.){fx=peelF(w+vec2(e,0));fy=peelF(w+vec2(0,e));} float lo=smoothstep(2.6,.2,vW.y)*.035;
   float th=.665-lo, pe=smoothstep(th,th+.012,f); vec4 s=texture(tNoise,w*vec2(.23,.05)); vec4 s2=texture(tNoise,w*.11);
   vec2 g=vec2(smoothstep(th,th+.02,fx)-smoothstep(th,th+.02,f),smoothstep(th,th+.02,fy)-smoothstep(th,th+.02,f));
   float crk=texture(tNoise,w*.10+.2).z; crk=(1.-smoothstep(.0,.07,crk))*smoothstep(.45,.6,s2.x);
   alb*=a*(.80+.42*s2.y)*(1.-.28*smoothstep(.45,.85,s.x)); alb=mix(alb,alb*vec3(.62,.52,.42),smoothstep(1.3,.0,vW.y)*.55);
   vec3 under=mix(vec3(.30,.205,.115),vC.rgb*.42,.45)*a*(.75+.5*s.y); alb=mix(alb,under,pe*.9); alb*=1.-crk*.45;
   nm=nm*(1.-pe*.5)-vec2(1,1)*0.; mat3 M=cot(N,vW,vUV); n=normalize(M*vec3(nm-0.*nm,1.)); 
   vec3 tx=abs(N.x)>.6?vec3(0,0,1):vec3(1,0,0), ty=abs(N.y)>.6?vec3(0,0,1):vec3(0,1,0); n=normalize(n+(tx*g.x+ty*g.y)*1.1); rough=.88;
  } else {
   alb*=a; vec3 T3; if(ground){n=normalize(vec3(N.x+nm.x,N.y,N.z+nm.y));}
   else n=normalize(cot(N,vW,vUV)*vec3(nm,1.));
   if(ground){ vec4 q=texture(tNoise,vW.xz*.021+.11), q2=texture(tNoise,vW.xz*.13);
    alb*=.72+.55*q2.x; alb=mix(alb,alb*vec3(1.12,.90,.66),smoothstep(.4,.8,q.y));
    float wet=q.x*.75+q2.y*.22+vWear*.25; float pud=smoothstep(.585,.625,wet-A.a*.06); float damp=smoothstep(.50,.62,wet);
    alb*=mix(1.,.55,damp); rough=mix(rough,rough*.62,damp); rough=mix(rough,.035,pud); n=normalize(mix(n,vec3(0,1,0),pud*.985)); alb=mix(alb,alb*.45,pud); ao=mix(ao,1.,pud); }
   if(m==1u||m==4u){ alb*=.75+.5*texture(tNoise,(vW.xz+vW.yy)*.09).x; }
   if(m==9u||m==8u||m==5u||m==19u||m==21u){ float ns=texture(tNoise,vUV*2.3+vL.xy).x; float w=vWear*smoothstep(.20,.58,ns+.12*float(m==9u));
     if(m==9u){alb=mix(alb,vec3(.66,.57,.43),w*.85);rough=mix(rough,.24,vWear*.7);metal=mix(metal,.95,vWear);} else if(m==5u) alb=mix(alb,alb*1.8,w*.6); else alb=mix(alb,vec3(.42,.36,.30),w*.5); }
   if(m==18u) flag=.25; if(m==17u||m==11u||m==10u) flag=.5;
  }
 } else if(m==22u){ vec4 s=texture(tSign,vUV); 
#ifdef ALPHA_TEST
if(s.a<.35+.3*ign(gl_FragCoord.xy+uSunDir.w*5.588)) discard;
#endif
 alb*=pow(s.rgb,vec3(2.2)); alb*=.72+.5*texture(tNoise,vW.xy*.2+vW.z*.2).x; rough=.75; }
 else if(m==24u){ flag=1.; metal=vWear; rough=.5; }
 else if(m==25u){ alb*=.5; rough=.045; float t=uCam.w; vec4 w1=texture(tNoise,vW.xz*.16+t*.017),w2=texture(tNoise,vW.xz*.21-t*.013); n=normalize(vec3((w1.x-w2.y)*.13,1,(w1.y-w2.x)*.13)); }
 else if(m==26u){ rough=.12+.18*texture(tNoise,vUV*3.).x; metal=1.; }
 else if(m==27u){ rough=.86; alb*=.7+.5*texture(tNoise,vUV*4.).x; }
 else if(m==28u){ flag=.25; rough=.95; alb*=.72+.45*texture(tNoise,vUV*.6).x; vec4 s=texture(tNoise,vUV*.35); n=normalize(n+vec3(s.x-.5,0,s.y-.5)*.35); }
 else if(m==29u){ float d=texture(tNoise,vL.xz*.6+vL.y*.4).x; float du=smoothstep(.45,.8,d); rough=mix(.16,.5,du); alb*=mix(1.,.82,du); alb=mix(alb,vec3(.30,.17,.09),smoothstep(.72,.78,texture(tNoise,vL.zy*.9+vL.x*.7).x)*smoothstep(.75,.35,vL.y)); }
 else if(m==30u){ rough=.24+.2*texture(tNoise,vUV*5.).x; metal=1.; }
 n=normalize(n); alb+=uFlash;
 // Geometric specular AA keeps grazing bevels from sparkling.
 vec3 dx=dFdx(n),dy=dFdy(n); float k=min(.18,.25*(dot(dx,dx)+dot(dy,dy))); rough=sqrt(sqrt(sat(rough*rough*rough*rough+k*k)));
 oAlb=vec4(pow(sat(alb*mix(1.,ao,.55)),vec3(1./2.2)),metal); oNrm=vec4(octE(n),rough,flag);
})";

// ---------------------------------------------------------------- shared lighting code
static const char* LIGHT_LIB = R"(
layout(binding=5) uniform sampler2DShadow tSun; layout(binding=6) uniform sampler2DShadow tDyn; layout(binding=7) uniform sampler3D tGi[3]; layout(binding=10) uniform sampler2D tSky;
float shStat(vec3 p,float bias){vec4 s=uSunVP*vec4(p,1);vec3 c=vec3(s.xy*.5+.5,s.z-bias);if(any(greaterThan(abs(c.xy-.5),vec2(.5))))return 1.;return texture(tSun,c);}
float shDyn(vec3 p,float bias){vec4 s=uDynVP*vec4(p,1);vec3 c=vec3(s.xy*.5+.5,s.z-bias);if(any(greaterThan(abs(c.xy-.5),vec2(.49)))||c.z>1.)return 1.;return texture(tDyn,c);}
float sunShadow(vec3 p,vec3 n,float rnd){float r=0.;vec3 q=p+n*.045;int A=uMisc.z>0.?4:8,B=uMisc.z>0.?2:4;for(int i=0;i<A;i++){float a=(float(i)+rnd)*2.399963,d=sqrt((float(i)+.5)/float(A));vec2 o=vec2(cos(a),sin(a))*d;
   vec4 s=uSunVP*vec4(q,1);vec3 c=vec3(s.xy*.5+.5+o*.00042,s.z-.00035);r+=any(greaterThan(abs(c.xy-.5),vec2(.5)))?1.:texture(tSun,c);}
 r/=float(A);if(r>0.){float e=0.;for(int i=0;i<B;i++){float a=(float(i)+rnd)*2.399963;vec2 o=vec2(cos(a),sin(a))*sqrt((float(i)+.5)/float(B))*.0012;vec4 s=uDynVP*vec4(q,1);vec3 c=vec3(s.xy*.5+.5+o,s.z-.0012);e+=any(greaterThan(abs(c.xy-.5),vec2(.49)))?1.:texture(tDyn,c);}r*=e/float(B);}
 return r;}
// L1 spherical harmonics, one texture per colour channel: xyz = directional, w = ambient.
vec3 gi(vec3 p,vec3 n){vec3 c=(p-uGiLo.xyz)/uGiSize.xyz;vec4 r=texture(tGi[0],c),g=texture(tGi[1],c),b=texture(tGi[2],c);vec4 k=vec4(n,1);return max(vec3(dot(r,k),dot(g,k),dot(b,k)),vec3(0));}
float hg(float mu,float g){return (1.-g*g)/(4.*PI*pow(1.+g*g-2.*g*mu,1.5));}
)";

static const char* AO_FS = R"(
in vec2 uv; out float o; layout(binding=0) uniform sampler2D tD; layout(binding=1) uniform sampler2D tN;
vec3 wp(vec2 u,float d){bool vm=d>.5;vec4 c=vec4(u*2.-1.,vm?d*2.-1.:d*2.,1);vec4 w=(vm?uInvVMVP:uInvVP)*c;return w.xyz/w.w;}
void main(){float d=texelFetch(tD,ivec2(gl_FragCoord.xy)*2,0).r;if(d==0.){o=1.;return;}vec2 u=(vec2(ivec2(gl_FragCoord.xy)*2)+.5)*uRes.zw;vec3 p=wp(u,d);vec3 n=octD(texelFetch(tN,ivec2(gl_FragCoord.xy)*2,0).xy);
 float z=distance(p,uCam.xyz);bool vm=d>.5;float R=vm?.05:.65;float px=min(R/z*uRes.y*(vm?.9:.75),uRes.y*.12);if(px<2.){o=1.;return;}
 float rnd=ign(gl_FragCoord.xy+5.588238*mod(uSunDir.w,32.));float occ=0.;int N=uMisc.z>0.?5:9;
 for(int i=0;i<N;i++){float a=(float(i)+rnd)*2.399963,r=(float(i)+fract(rnd*7.3)+.2)/float(N);vec2 s=u+vec2(cos(a),sin(a))*r*px*uRes.zw;float sd=textureLod(tD,s,0.).r;if(sd==0.||(sd>.5)!=vm)continue;
  vec3 v=wp(s,sd)-p;float l=length(v);occ+=max(0.,dot(v/l,n)-.08)*sat(1.-l*l/(R*R*1.6));}
 o=pow(sat(1.-occ*2.1/float(N)),1.35);})";

static const char* AOBLUR_FS = R"(
in vec2 uv; out float o; layout(binding=0) uniform sampler2D tAO; layout(binding=1) uniform sampler2D tD;
void main(){vec2 t=1./vec2(textureSize(tAO,0));float d0=textureLod(tD,uv,0.).r;float s=0.,w=0.;for(int y=-1;y<=2;y++)for(int x=-1;x<=2;x++){vec2 q=uv+(vec2(x,y)-.5)*t;float d=textureLod(tD,q,0.).r;float k=exp(-abs(d-d0)/max(d0,1e-5)*30.);s+=k*textureLod(tAO,q,0.).r;w+=k;}o=w>0.?s/w:1.;})";

static const char* VOL_FS = R"(
in vec2 uv; out vec4 o; layout(binding=0) uniform sampler2D tD; layout(binding=2) uniform sampler2D tNoise;
void main(){float d=texelFetch(tD,ivec2(gl_FragCoord.xy)*2,0).r;vec4 w=uInvVP*vec4(uv*2.-1.,d>.5?1.:max(d*2.,1e-5),1);vec3 e=w.xyz/w.w-uCam.xyz;float L=length(e);vec3 r=e/L;if(d>.5)L=.4;L=min(L,d==0.?mix(60.,18.,sat(r.y*2.2)):75.);
 float rnd=ign(gl_FragCoord.xy+5.588238*mod(uSunDir.w,64.));int N=uMisc.z>0.?5:10;float tr=1.;vec3 s=vec3(0);float ph=hg(dot(r,uSunDir.xyz),.55)*1.1+.055;float prev=0.;
 for(int i=0;i<N;i++){float a=(float(i)+rnd)/float(N);float t=L*a*a;float dt=max(t-prev,.0);prev=t;vec3 p=uCam.xyz+r*t;
  float den=.0042*uSunCol.w*exp(-max(p.y,0.)*.075)*(.45+1.1*texture(tNoise,p.xz*.012+p.y*.02+uCam.w*.002).x);
  float sh=shStat(p,.0004);vec3 L0=uSunCol.rgb*ph*sh+gi(p,vec3(0,.3,0))*.34;float a2=exp(-den*dt);s+=tr*L0*(1.-a2);tr*=a2;}
 o=vec4(s,tr);})";

static const char* LIGHT_FS = R"(
in vec2 uv; layout(location=0) out vec4 o;
layout(binding=0) uniform sampler2D tD; layout(binding=1) uniform sampler2D tAlb; layout(binding=2) uniform sampler2D tN; layout(binding=3) uniform sampler2D tAO; layout(binding=4) uniform sampler2D tVol; layout(binding=11) uniform sampler2D tHist; layout(binding=12) uniform samplerCubeArray tCube;
uniform int uCapture;
vec3 wp(vec2 u,float d){bool vm=d>.5;vec4 c=vec4(u*2.-1.,vm?d*2.-1.:d*2.,1);vec4 w=(vm?uInvVMVP:uInvVP)*c;return w.xyz/w.w;}
vec3 env(vec3 p,vec3 r,float rough){float lod=rough*5.5;if(uCapture==1)return textureLod(tSky,dirUV(r),lod+1.).rgb*.6;
 vec3 s=vec3(0);float w=0.;for(int i=0;i<4;i++){float k=1./(.5+pow(distance(p,uProbe[i].xyz),4.));s+=k*textureLod(tCube,vec4(r,i),lod).rgb;w+=k;}return s/w;}
float D(float nh,float a){float a2=a*a;float d=nh*nh*(a2-1.)+1.;return a2/(PI*d*d);}
float V(float nl,float nv,float a){float k=a*.5+.0001;return .25/((nl*(1.-k)+k)*(nv*(1.-k)+k));}
vec3 brdf(vec3 n,vec3 v,vec3 l,vec3 dif,vec3 f0,float a){float nl=sat(dot(n,l));if(nl<=0.)return vec3(0);vec3 h=normalize(v+l);float nv=sat(dot(n,v))+1e-3;vec3 F=f0+(1.-f0)*pow(1.-sat(dot(v,h)),5.);return (dif/PI+F*min(D(sat(dot(n,h)),a),60.)*V(nl,nv,a))*nl;}
void main(){
 ivec2 px=ivec2(gl_FragCoord.xy);float d=texelFetch(tD,px,0).r;vec2 q=uv*2.-1.;
 vec4 far=uInvVP*vec4(q,1e-4,1);vec3 ray=normalize(far.xyz/far.w-uCam.xyz);vec3 c;
 if(d==0.){c=textureLod(tSky,dirUV(ray),0.).rgb;float mu=dot(ray,uSunDir.xyz);c+=vec3(9.,6.2,3.4)*smoothstep(.9993,.9998,mu);}
 else{
  vec4 A=texelFetch(tAlb,px,0),G=texelFetch(tN,px,0);vec3 alb=pow(A.rgb,vec3(2.2)),n=octD(G.xy);float rough=G.z,flag=G.w,metal=A.a;bool vm=d>.5;
  vec3 p=wp(uv,d),v=normalize(uCam.xyz-p);
  if(flag>.9){c=alb*metal*24.;}
  else{
   float rnd=ign(gl_FragCoord.xy+5.588238*mod(uSunDir.w,64.))*6.;float ao=uCapture==1?1.:texture(tAO,uv).r;
   if(dot(n,v)<0.)n=normalize(n-v*dot(n,v)*1.02);
   vec3 dif=alb*(1.-metal),f0=mix(vec3(.04),alb,metal);if(flag>.2&&flag<.6)f0*=.35;float a=max(rough*rough,.002);
   vec3 L=uSunDir.xyz;float sh=dot(n,L)>0.||(flag>.2&&flag<.3)?sunShadow(p,n,rnd):0.;
   c=brdf(n,v,L,dif,f0,max(a,.012))*uSunCol.rgb*sh*mix(1.,ao,.35);
   if(flag>.2&&flag<.3){float back=sat(-dot(n,L));c+=dif*uSunCol.rgb*sh*back*.45/PI;} // thin cloth and leaves glow
   vec3 gp=p+n*(vm?.0:.55);vec3 ir=gi(gp,n);ir=mix(ir,vec3(dot(ir,vec3(.3,.55,.15))),.42)*vec3(2.95,2.62,2.06)+vec3(.075,.062,.046);vec3 am=gi(gp,vec3(0));
   vec3 aoc=mix(vec3(ao),vec3(1),alb*.35*ao); c+=dif*ir*aoc;
   if(flag>.4&&flag<.6)c+=dif*am*.25*pow(1.-sat(dot(n,v)),3.);
   vec3 r=reflect(-v,n);float nv=sat(dot(n,v));vec3 F=f0+(max(vec3(1.-rough),f0)-f0)*pow(1.-nv,5.);
   vec3 e=env(p,r,rough);float occ=sat(dot(am,vec3(.45)))/(sat(dot(am,vec3(.45)))+.10);e*=mix(occ,1.,vm?.55:.25)*(vm?1.9:1.);
   float k=0.;if(uCapture==0&&rough<.22&&!vm&&uMisc.z==0.){ // screen-space reflections for puddles, water and glossy tile
    float jt=ign(gl_FragCoord.xy+3.1*mod(uSunDir.w,64.));vec3 s0=p+n*.02;float t=.15+jt*.15;float st=.22;vec3 hit=vec3(0);
    for(int i=0;i<30;i++){vec3 s=s0+r*t;vec4 h=uVP*vec4(s,1);if(h.w<.05)break;vec2 u=h.xy/h.w*.5+.5;if(any(greaterThan(abs(u-.5),vec2(.5))))break;float sd=textureLod(tD,u,0.).r;if(sd>.5){t+=st;continue;}
     float zr=h.w,zs=sd>0.?uRes.x*0.+(.05/(sd*2.)):1e4;if(zr>zs&&zr-zs<max(.35,st*1.8)){ // refine
       float lo=t-st,hi=t;for(int j=0;j<4;j++){float m=(lo+hi)*.5;vec4 hh=uVP*vec4(s0+r*m,1);vec2 uu=hh.xy/hh.w*.5+.5;float dd=textureLod(tD,uu,0.).r;if(hh.w>(.05/max(dd*2.,1e-6)))hi=m;else lo=m;}
       vec3 hp=s0+r*hi;vec4 pp=uPrevVP*vec4(hp,1);vec2 pu=pp.xy/pp.w*.5+.5;if(all(lessThan(abs(pu-.5),vec2(.5)))){hit=textureLod(tHist,pu,rough*4.).rgb;vec2 ed=smoothstep(.5,.40,abs(pu-.5));k=ed.x*ed.y*smoothstep(.22,.10,rough);}break;}
     t+=st;st*=1.14;}
    e=mix(e,hit,k);}
   c+=e*F*mix(ao,1.,.4);
   int nLights=int(uMisc.x);for(int i=0;i<nLights;i++){vec3 l=uLightPos[i].xyz-p;float dd=dot(l,l),R=uLightPos[i].w;if(dd>R*R)continue;float at=sat(1.-dd*dd/(R*R*R*R));at*=at/(dd+.06);l*=inversesqrt(dd);float wrap=vm?.25:0.;vec3 nn=normalize(n+l*wrap);c+=brdf(nn,v,l,dif,f0,max(a,.04))*uLightCol[i].rgb*at*mix(1.,ao,.6);}
  }
  if(uCapture==0&&!vm){float dist=length(p-uCam.xyz);if(dist>75.){float f=1.-exp(-(dist-75.)*.0016*exp(-max(p.y,0.)*.012));vec3 hz=textureLod(tSky,vec2(dirUV(ray).x,.485),5.).rgb*.82;c=mix(c,hz,f);}}
 }
 if(uCapture==0&&d<=.5){vec4 V4=texture(tVol,uv);c=c*V4.a+V4.rgb;}
 o=vec4(even(min(c,vec3(60.)),ign(gl_FragCoord.xy+5.588238*mod(uSunDir.w,64.))),1);
})";

// ---------------------------------------------------------------- transparent
static const char* GLASS_FS = R"(
in vec3 vW; in vec3 vN; in vec2 vUV; in vec4 vC; flat in uint vMat; out vec4 o; layout(binding=12) uniform samplerCubeArray tCube;
void main(){vec3 n=normalize(vN),v=normalize(uCam.xyz-vW);if(dot(n,v)<0.)n=-n;vec3 r=reflect(-v,n);float F=.05+.95*pow(1.-sat(dot(n,v)),5.);
 vec3 s=vec3(0);float w=0.;for(int i=0;i<4;i++){float k=1./(.5+pow(distance(vW,uProbe[i].xyz),4.));s+=k*textureLod(tCube,vec4(r,i),.6).rgb;w+=k;}
 float sh=shStat(vW+n*.05,.0006);vec3 h=normalize(v+uSunDir.xyz);float sp=pow(sat(dot(n,h)),900.)*24.*sh;float a=mix(.10,.92,F);o=vec4(vC.rgb*.25*gi(vW,n)*(.10/max(a,.1))+s/w*F/a+uSunCol.rgb*sp*.08,a);})";

static const char* PART_VS = R"(
struct P{vec4 a,b,c,d;}; layout(std430,binding=2) readonly buffer Parts{P parts[];};
out vec2 q; flat out vec4 vCol; flat out vec4 vK; out vec3 vW; flat out vec3 vLit; out float vDepth;
void main(){P p=parts[gl_InstanceID];vec2 c=vec2(gl_VertexID&1,gl_VertexID>>1)*2.-1.;q=c;vCol=p.b;vK=p.c;
 // a: pos,size  b: colour,alpha  c: type,rotation,seed,emissive  d: velocity axis,length
 mat4 iv=uView;vec3 X=vec3(iv[0][0],iv[1][0],iv[2][0]),Y=vec3(iv[0][1],iv[1][1],iv[2][1]);vec3 w;
 if(p.d.w>0.){vec3 ax=normalize(p.d.xyz),vd=normalize(uCam.xyz-p.a.xyz);vec3 sd=normalize(cross(ax,vd));w=p.a.xyz+sd*c.x*p.a.w+ax*c.y*p.d.w;}
 else{float s=sin(p.c.y),co=cos(p.c.y);vec2 e=vec2(c.x*co-c.y*s,c.x*s+c.y*co);w=p.a.xyz+(X*e.x+Y*e.y)*p.a.w;}
 vW=w;float sh=(shStat(p.a.xyz,.0005)+shStat(p.a.xyz+vec3(0,.6,0),.0005))*.5;vec3 r=normalize(p.a.xyz-uCam.xyz);
 vLit=uSunCol.rgb*sh*(.10+hg(dot(r,uSunDir.xyz),.45)*.9)+gi(p.a.xyz,vec3(0,.4,0))*.75;
 for(int i=0;i<int(uMisc.x);i++){vec3 l=uLightPos[i].xyz-p.a.xyz;float dd=dot(l,l),R=uLightPos[i].w;if(dd<R*R)vLit+=uLightCol[i].rgb*.055*sat(1.-dd/(R*R))/(dd+.35);}
 gl_Position=uVP*vec4(w,1);gl_Position.xy+=uJit.xy*gl_Position.w*0.;vDepth=gl_Position.w;})";
static const char* PART_FS = R"(
in vec2 q; flat in vec4 vCol; flat in vec4 vK; in vec3 vW; flat in vec3 vLit; in float vDepth; out vec4 o; layout(binding=0) uniform sampler2D tD; layout(binding=2) uniform sampler2D tNoise;
void main(){float d=texelFetch(tD,ivec2(gl_FragCoord.xy),0).r;float zs=d>.5?.35:.05/max(d*2.,1e-6);int t=int(vK.x+.5);float r=length(q);float a=0.;vec3 c=vCol.rgb;float soft=sat((zs-vDepth)/(t==0?.6:.12))*sat((vDepth-.25)*1.6);if(soft*vCol.a<.002)discard;float tm=uCam.w;
 if(t==0){float n=texture(tNoise,q*.16+vK.z+vec2(0,-tm*.012)).x,n2=texture(tNoise,q*.37+vK.z*3.+vec2(tm*.01,0)).y;a=smoothstep(1.,.15,r+(n-.5)*.9+(n2-.5)*.5);float lit=.72+.55*sat(dot(vec3(q,.3),(uView*vec4(uSunDir.xyz,0)).xyz)*.5+n2*.7);c*=vLit*lit;} // smoke
 else if(t==1){vec2 p=q;p.y=p.y*.5+.5;float n=texture(tNoise,vec2(q.x*.22+vK.z,q.y*.13-tm*.42+vK.z)).x,n2=texture(tNoise,vec2(q.x*.5+vK.z,q.y*.24-tm*.75)).y;float w=(1.-p.y)*.75+.10;a=smoothstep(w,w*.2,abs(q.x+(n-.5)*.9*p.y))*smoothstep(1.,.45,p.y+(n2-.5)*.7)*smoothstep(0.,.08,p.y);c=mix(vec3(1.,.30,.06),vec3(1.,.74,.36),a)*vK.w*a;} // flame
 else if(t==2){a=smoothstep(1.,0.,abs(q.x))*smoothstep(1.,.6,abs(q.y));c*=vK.w;} // streak
 else if(t==3){float an=atan(q.y,q.x);float s=pow(abs(cos(an*2.5+vK.z)),7.);float ray=smoothstep(.95,.0,r/(.24+.76*s));a=max(ray*ray,exp(-r*r*16.));c=mix(c,vec3(1.,.95,.82),a)*vK.w*a;} // muzzle star
 else if(t==4){a=exp(-r*r*5.)*(1.-smoothstep(.8,1.,r));c*=vK.w*a;} // glow
 else if(t==5){a=smoothstep(1.,.7,r);c*=vLit*1.4;} // chip
 else if(t==6){a=smoothstep(1.,.86,r)*.5*(1.-smoothstep(.80,.60,r));c*=vK.w;} // shock ring
 a*=vCol.a*soft;if(a<.002)discard;o=vec4(c*a,(t==1||t==2||t==3||t==4||t==6)?a*.15:a);})";

static const char* DECAL_VS = R"(
struct D{vec4 p,x,y;}; layout(std430,binding=2) readonly buffer Dec{D dec[];}; out vec2 q; flat out float vSeed; flat out vec3 vX,vY;
void main(){D e=dec[gl_InstanceID];vec2 c=vec2(gl_VertexID&1,gl_VertexID>>1)*2.-1.;q=c;vSeed=e.x.w;vX=normalize(e.x.xyz);vY=normalize(e.y.xyz);vec3 w=e.p.xyz+e.x.xyz*c.x*e.p.w+e.y.xyz*c.y*e.p.w;gl_Position=uVP*vec4(w,1);gl_Position.z+=.00012*gl_Position.w;})";
static const char* DECAL_FS = R"(
in vec2 q; flat in float vSeed; flat in vec3 vX,vY; layout(location=0) out vec4 oA; layout(location=1) out vec4 oN; layout(binding=2) uniform sampler2D tNoise;
void main(){float r=length(q)+(texture(tNoise,q*.12+vSeed).x-.5)*.55;vec3 n=normalize(cross(vX,vY));if(vSeed<0.){float a=smoothstep(1.,.2,r)*.8;if(a<.02)discard;oA=vec4(vec3(.10,.085,.07),a);oN=vec4(octE(n),.95,a*.6);return;}
 float hole=smoothstep(.24,.16,r),ring=smoothstep(.85,.45,r);if(ring<.03)discard;vec2 d=normalize(q+1e-4);n=normalize(n+(vX*d.x+vY*d.y)*(hole>.5?-1.2:.55)*(1.-hole*.4));
 oA=vec4(mix(vec3(.80,.74,.66),vec3(.07,.055,.05),hole),ring*.85);oN=vec4(octE(n),.93,ring);})";

// ---------------------------------------------------------------- post
static const char* TAA_FS = R"(
in vec2 uv; out vec4 o; layout(binding=0) uniform sampler2D tC; layout(binding=1) uniform sampler2D tH; layout(binding=2) uniform sampler2D tD; uniform int uReset;
vec3 Y(vec3 c){c=c/(1.+max(c.r,max(c.g,c.b)));return vec3(dot(c,vec3(.25,.5,.25)),dot(c,vec3(.5,0,-.5)),dot(c,vec3(-.25,.5,-.25)));}
vec3 iY(vec3 y){vec3 c=vec3(y.x+y.y-y.z,y.x+y.z,y.x-y.y-y.z);c=max(c,vec3(0));return c/max(1.-max(c.r,max(c.g,c.b)),1e-3);}
vec3 cat(vec2 u){vec2 s=uRes.xy,p=u*s,c=floor(p-.5)+.5,f=p-c;vec2 w0=f*(-.5+f*(1.-.5*f)),w1=1.+f*f*(-2.5+1.5*f),w2=f*(.5+f*(2.-1.5*f)),w3=f*f*(-.5+.5*f),w12=w1+w2;vec2 a=(c-1.)/s,b=(c+w2/w12)/s,d=(c+2.)/s;
 vec4 r=vec4(texture(tH,vec2(b.x,a.y)).rgb,1)*w12.x*w0.y+vec4(texture(tH,vec2(a.x,b.y)).rgb,1)*w0.x*w12.y+vec4(texture(tH,b).rgb,1)*w12.x*w12.y+vec4(texture(tH,vec2(d.x,b.y)).rgb,1)*w3.x*w12.y+vec4(texture(tH,vec2(b.x,d.y)).rgb,1)*w12.x*w3.y;return max(r.rgb/r.a,vec3(0));}
void main(){ivec2 p=ivec2(gl_FragCoord.xy);vec3 m1=vec3(0),m2=vec3(0),lo=vec3(9),hi=vec3(-9),c0=vec3(0);float best=0.;ivec2 bp=p;
 for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){ivec2 q=clamp(p+ivec2(x,y),ivec2(0),ivec2(uRes.xy)-1);vec3 c=Y(texelFetch(tC,q,0).rgb);if(x==0&&y==0)c0=c;m1+=c;m2+=c*c;lo=min(lo,c);hi=max(hi,c);float d=texelFetch(tD,q,0).r;if(d>best){best=d;bp=q;}}
 vec2 pu=uv;if(best<=.5){vec2 u=(vec2(bp)+.5)*uRes.zw;vec4 w=uInvVP*vec4(u*2.-1.,max(best*2.,2e-5),1);vec4 pp=uPrevVP*vec4(w.xyz/w.w,1);pu=uv+(pp.xy/pp.w*.5+.5)-u;}
 if(uReset==1||any(greaterThan(abs(pu-.5),vec2(.5)))){o=vec4(even(iY(c0),ign(gl_FragCoord.yx+5.588238*mod(uSunDir.w,64.))),1);return;}
 vec3 mu=m1/9.,sg=sqrt(max(m2/9.-mu*mu,vec3(0)));vec3 a=max(lo,mu-1.15*sg),b=min(hi,mu+1.15*sg);vec3 h=Y(cat(pu));vec3 k=clamp(h,min(a,b),max(a,b));
 float mv=length((pu-uv)*uRes.xy);o=vec4(even(iY(mix(k,c0,best>.5?.16:mix(.075,.16,sat(mv*.08)))),ign(gl_FragCoord.yx+5.588238*mod(uSunDir.w,64.))),1);})";

static const char* BLUR_FS = R"(
in vec2 uv; out vec4 o; layout(binding=0) uniform sampler2D tC; layout(binding=1) uniform sampler2D tD;
void main(){float d=textureLod(tD,uv,0.).r;vec3 c=texture(tC,uv).rgb;if(d>.5||uMisc.y<=0.){o=vec4(c,1);return;}
 vec4 w=uInvVP*vec4(uv*2.-1.,max(d*2.,2e-5),1);vec4 p=uPrevVP*vec4(w.xyz/w.w,1);vec2 v=(uv-(p.xy/p.w*.5+.5))*uMisc.y;float l=length(v*uRes.xy);if(l<1.5){o=vec4(c,1);return;}v*=min(1.,uRes.x*.05/l);
 float r=ign(gl_FragCoord.xy)-.5;float n=1.;for(int i=0;i<9;i++){vec2 u=uv+v*((float(i)+.5+r)/9.-.5);if(textureLod(tD,u,0.).r>.5)continue;c+=texture(tC,u).rgb;n+=1.;}o=vec4(c/n,1);})";

static const char* DOWN_FS = R"(
in vec2 uv; out vec4 o; layout(binding=0) uniform sampler2D tC; uniform int uFirst;
vec3 s(vec2 u){vec3 c=texture(tC,u).rgb;if(uFirst==1){float l=max(c.r,max(c.g,c.b));c*=1./(1.+l*.12);c*=smoothstep(.15,2.2,l)*.75+.25;}return c;}
void main(){vec2 t=1./vec2(textureSize(tC,0));vec3 a=s(uv)*.125;for(int i=0;i<4;i++){vec2 k=vec2((i&1)*2-1,(i>>1)*2-1);a+=s(uv+k*t)*.125+s(uv+k*t*2.)*.03125;a+=s(uv+vec2(i<2?k.x:0.,i<2?0.:k.x)*t*2.)*.0625;}o=vec4(a,1);})";
static const char* UP_FS = R"(
in vec2 uv; out vec4 o; layout(binding=0) uniform sampler2D tC; void main(){vec2 t=1./vec2(textureSize(tC,0));vec3 a=texture(tC,uv).rgb*4.;a+=(texture(tC,uv+vec2(t.x,0)).rgb+texture(tC,uv-vec2(t.x,0)).rgb+texture(tC,uv+vec2(0,t.y)).rgb+texture(tC,uv-vec2(0,t.y)).rgb)*2.;
 a+=texture(tC,uv+t).rgb+texture(tC,uv-t).rgb+texture(tC,uv+vec2(t.x,-t.y)).rgb+texture(tC,uv+vec2(-t.x,t.y)).rgb;o=vec4(a/16.,1);})";
static const char* EXPO_FS = R"(
out vec4 o; layout(binding=0) uniform sampler2D tC; layout(binding=1) uniform sampler2D tPrev; uniform float uDt;
void main(){float s=0.,w=0.;int L=textureQueryLevels(tC)-1;for(int y=0;y<6;y++)for(int x=0;x<10;x++){vec2 u=(vec2(x,y)+.5)/vec2(10,6);float k=1.-.6*length(u-.5);vec3 c=textureLod(tC,u,float(L)).rgb;s+=k*log(dot(c,vec3(.25,.6,.15))+.02);w+=k;}
 float e=exp(s/w);float t=clamp(.209/pow(e,.75),.19,1.5);float p=texelFetch(tPrev,ivec2(0),0).r;o=vec4(p<=0.||uDt<0.?t:mix(t,p,exp(-uDt*2.2)));})";

static const char* FINAL_FS = R"(
in vec2 uv; out vec4 o; layout(binding=0) uniform sampler2D tC; layout(binding=1) uniform sampler2D tB; layout(binding=2) uniform sampler2D tE; layout(binding=3) uniform sampler2D tD;
uniform vec4 uGrade;   // hurt 0..1, desaturate 0..1, fade to black, ads 0..1
uniform vec4 uView2;   // letterbox fraction, menu shade, out w, out h
uniform float uSharp;
vec3 film(vec3 x){x*=1.05;vec3 a=(x*(2.51*x+.03))/(x*(2.43*x+.59)+.14);vec3 b=1.-exp(-x*1.35);return sat(mix(b,a,.30));}
void main(){vec2 t=uRes.zw;vec3 c=texture(tC,uv).rgb;float d=texture(tD,uv).r;
 if(uGrade.w>.01&&d>.5){float z=.02/max((d-.5)*2.,1e-5);float coc=uGrade.w*clamp(abs(z-.30)*9.,0.,1.)*uRes.y*.0062;if(z<.24||z>.5){vec3 a=c;float w=1.;int T=uMisc.z>0.?8:16;for(int i=0;i<T;i++){float g=float(i)*2.399963,r=sqrt((float(i)+.5)/float(T))*coc;vec2 u=uv+vec2(cos(g),sin(g))*r*t;if(texture(tD,u).r>.5||r<coc*.5){a+=texture(tC,u).rgb;w+=1.;}}c=a/w;}}
 else{vec3 n=texture(tC,uv+vec2(t.x,0)).rgb+texture(tC,uv-vec2(t.x,0)).rgb+texture(tC,uv+vec2(0,t.y)).rgb+texture(tC,uv-vec2(0,t.y)).rgb;vec3 lo=min(c,n*.25);c=max(c+(c-n*.25)*uSharp,lo*.5);}
 vec3 b=texture(tB,uv).rgb;c=mix(c,b,.09)+b*.02;c*=texture(tE,vec2(.5)).r;
 vec2 e=uv-.5;float vg=smoothstep(.98,.28,length(e*vec2(1.12,1.0)));c*=mix(.46,1.,vg);
 float pk=max(c.r,max(c.g,c.b));c=mix(c,vec3(dot(c,vec3(.3,.55,.15))),.04+.10*sat(pk*.3-.3));c=film(c);float l=dot(c,vec3(.25,.62,.13));
 c=mix(vec3(l),c,1.05);c=mix(c*vec3(.97,.98,1.04),c*vec3(1.045,1.0,.90),smoothstep(.05,.6,l)); // cool shadows, amber highlights
 c=pow(sat(c),vec3(1./2.2));c=mix(c,c*c*(3.-2.*c),.10);c+=vec3(.018,.013,.006)*(1.-l);
 float hv=smoothstep(.25,.85,length(e*vec2(1.,1.15)));c=mix(c,vec3(dot(c,vec3(.3,.6,.1)))*vec3(1.03,.98,.92),uGrade.y*.72);c=mix(c,c*vec3(.55,.18,.13),uGrade.x*hv);
 if(uView2.y>0.){float s=smoothstep(.62,.02,uv.x)*uView2.y;c*=mix(1.,.24,s)*mix(1.,.72,uView2.y);}
 c*=1.-uGrade.z;c+=(hash1(gl_FragCoord.xy+fract(uCam.w)*311.)-.5)*.018;if(abs(uv.y-.5)>.5-uView2.x)c=vec3(0);o=vec4(c,1);})";

// ---------------------------------------------------------------- 2D
static const char* UI_VS = R"(
layout(location=0) in vec2 aP; layout(location=1) in vec2 aT; layout(location=2) in vec4 aC; uniform vec2 uS; out vec2 t; out vec4 c; void main(){t=aT;c=aC;gl_Position=vec4(aP/uS*vec2(2,-2)+vec2(-1,1),0,1);})";
static const char* UI_FS = R"(
in vec2 t; in vec4 c; out vec4 o; layout(binding=0) uniform sampler2D tF; void main(){float a=t.x<0.?1.:texture(tF,t).r;o=vec4(c.rgb,c.a*a);})";
