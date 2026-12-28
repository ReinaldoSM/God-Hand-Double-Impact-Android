// Double Impact Android | Morebs | GPL-3.0
package io.github.morebs.doubleimpact.test;

import android.content.Context;
import android.graphics.*;
import android.view.*;

final class TouchPad extends View {
    private static native void send(long state);
    private static final String[] names = {"SEL","L3","R3","START","▲","▶","▼","◀","L2","R2","L1","R1","△","○","×","□"};
    private final float[] x = new float[18], y = new float[18];
    private final int[] owner = {-1,-1};
    private final float[] ax = new float[2], ay = new float[2];
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private float unit;
    private int buttons;

    TouchPad(Context context) {
        super(context);
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        paint.setTextAlign(Paint.Align.CENTER);
        setClickable(true);
        clear();
    }

    private void point(int i,float px,float py) { x[i]=px; y[i]=py; }
    @Override protected void onSizeChanged(int w,int h,int oldW,int oldH) {
        unit = Math.min(w/1.65f,h);
        float edge=(getRootWindowInsets()==null?0:getRootWindowInsets().getInsets(WindowInsets.Type.displayCutout()).left);
        float l = Math.max(edge+unit*.18f, w*.107f);
        float r = w-Math.max(unit*.18f,w*.107f);
        float d=unit*.119f, row=h*.431f;
        point(8,l-d*.63f,h*.095f); point(10,l+d*.63f,h*.095f);
        point(9,r+d*.63f,h*.095f); point(11,r-d*.63f,h*.095f);
        point(0,w*.435f,h*.91f); point(3,w*.565f,h*.91f);
        for(int i=0;i<4;i++){
            float dx=(i==1?d:i==3?-d:0), dy=(i==2?d:i==0?-d:0);
            point(4+i,l+dx,row+dy);point(12+i,r+dx,row+dy);
        }
        point(16,l,h*.787f);point(17,r,h*.787f);
        point(1,l+unit*.204f,h*.83f);point(2,r-unit*.204f,h*.83f);
    }
    private float radius(int i) {
        return unit*(i>=16?.135f:i<4?.045f:i<8?.052f:i<12?.061f:.071f);
    }
    @Override protected void onDraw(Canvas c) {
        for(int i=0;i<18;i++) {
            float rad=radius(i);
            boolean active=i<16 ? (buttons&(1<<i))!=0 : owner[i-16]!=-1;
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(active?0xb3b34212:0x66130e0d);
            c.drawCircle(x[i],y[i],rad,paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(unit*.004f);
            paint.setColor(active?0xffffbc53:0x9effecd0);
            c.drawCircle(x[i],y[i],rad,paint);
            paint.setStyle(Paint.Style.FILL);
            if(i>=16) {
                int a=i-16;
                c.drawCircle(x[i]+ax[a]*rad*.68f,y[i]+ay[a]*rad*.68f,rad*.36f,paint);
            } else {
                paint.setTextSize(unit*(i<4?.024f:i>=12?.068f:.042f));
                paint.setColor(active?0xffffffff:0xddeee3d6);
                c.drawText(names[i],x[i],y[i]-(paint.ascent()+paint.descent())*.5f,paint);
            }
        }
    }
    private void release(int a){ owner[a]=-1;ax[a]=ay[a]=0; }
    void clear(){release(0);release(1);buttons=0;send(0);invalidate();}
    private long stick(int a) {
        if(owner[a]<0)return 0L;
        return (1L<<(48+a)) | ((long)Math.round(128+127*ax[a])<<(16+16*a))
                            | ((long)Math.round(128+127*ay[a])<<(24+16*a));
    }
    @Override public boolean onTouchEvent(MotionEvent e) {
        int action=e.getActionMasked();
        if(action==MotionEvent.ACTION_CANCEL){clear();return true;}
        int up=action==MotionEvent.ACTION_POINTER_UP||action==MotionEvent.ACTION_UP ? e.getActionIndex():-1;
        if(up>=0)for(int j=0;j<2;j++)if(owner[j]==e.getPointerId(up))release(j);
        buttons=0;
        for(int i=0;i<e.getPointerCount();i++){
            if(i==up)continue;
            int id=e.getPointerId(i);
            float px=e.getX(i),py=e.getY(i);
            int target=owner[0]==id?16:owner[1]==id?17:-1;
            if(target<0){
                float best=1.39f;
                for(int j=0;j<18;j++){
                    if(j>=16 && owner[j-16]>=0)continue;
                    float dx=px-x[j],dy=py-y[j],rad=radius(j);
                    float dist=(dx*dx+dy*dy)/(rad*rad);
                    if(dist<best){target=j;best=dist;}
                }
            }
            if(target>=16){
                int a=target-16;owner[a]=id;
                float dx=px-x[target],dy=py-y[target];
                float norm=Math.max((float)Math.sqrt(dx*dx+dy*dy),unit*.091f);
                ax[a]=dx/norm;ay[a]=dy/norm;
            }else if(target>=0) buttons|=1<<target;
        }
        send((1L<<50)|stick(0)|stick(1)|buttons);
        postInvalidateOnAnimation();
        return true;
    }
}
