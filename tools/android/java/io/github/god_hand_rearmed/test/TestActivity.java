// Double Impact Android | Morebs | GPL-3.0. Based on Rearmed's Android TestActivity.
package io.github.morebs.doubleimpact.test;

import android.app.*;
import android.content.*;
import android.graphics.*;
import android.graphics.drawable.*;
import android.net.Uri;
import android.os.Bundle;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.atomic.AtomicBoolean;

public class TestActivity extends Activity {
    static final int GOLD=0xffffbd48, PAPER=0xfffff0d8, MUTED=0xffd8bda8;
    static final AtomicBoolean copying=new AtomicBoolean();
    private SharedPreferences prefs;
    private File game,iso;
    private LinearLayout main,options,updatePanel;
    private final Updates updates=new Updates(this);
    private static final int[] SCALES={50,75,100,125,150,175,200,250,300,400};
    private int scale,touch;
    private boolean vertical;
    private int requiredPads(){return touch==0 ? 2 : 1;}
    private String padHint(){
        if(touch==0)return "Conecte dois controles por Bluetooth ou USB OTG.";
        return "P"+touch+" na tela. Conecte um controle para P"+(3-touch)+".";
    }
    private String scaleLabel(){
        if(scale==100)return "1× (PS2)";
        return Float.toString(scale/100f).replace(".0","").replace('.',',')+"×";
    }
    private final int[] skin={0,4}; // Import Alpha 03 preferences on first run.
    private boolean skipIntro,preparing;
    private boolean gles,fxaa,depth;
    private int filtering;
    private boolean testing;
    private TextView testStatus;
    private final Map<Integer,String> lastKeys = new HashMap<>();
    private final android.hardware.input.InputManager.InputDeviceListener listener =
        new android.hardware.input.InputManager.InputDeviceListener(){
            public void onInputDeviceAdded(int id){ refresh(); }
            public void onInputDeviceRemoved(int id){ lastKeys.remove(id);refresh(); }
            public void onInputDeviceChanged(int id){ refresh(); }
        };
    private String message="";
    private int px(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
    private LinearLayout col(LinearLayout row,int width) {
        LinearLayout col=new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(px(12),px(12),px(12),px(12));
        row.addView(col,new LinearLayout.LayoutParams(0,-2,width));
        return col;
    }
    private TextView label(LinearLayout root,String s,int size,int color,boolean title){
        TextView t=new TextView(this);
        t.setText(s);t.setTextSize(size);t.setTextColor(color);
        if(title)t.setTypeface(Typeface.create("sans-serif-condensed",Typeface.BOLD_ITALIC));
        t.setPadding(0,px(3),0,px(5));root.addView(t);return t;
    }
    private void button(LinearLayout root,String title,boolean primary,Runnable action){
        Button b=new Button(this);
        b.setText(title);b.setAllCaps(false);b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setTextColor(primary?0xff231308:PAPER);b.setTextSize(primary?17:14);
        b.setMinHeight(px(48));b.setPadding(px(12),px(7),px(12),px(7));
        StateListDrawable state=new StateListDrawable();
        for(int flag:new int[]{android.R.attr.state_pressed,android.R.attr.state_focused,0}){
            GradientDrawable shape=new GradientDrawable();
            shape.setColor(flag!=0?(primary?0xffffdf7b:0xff79361d):(primary?GOLD:0xff32221e));
            shape.setStroke(px(1),flag!=0?PAPER:(primary?GOLD:0xff76503b));shape.setCornerRadius(px(7));
            state.addState(flag==0?new int[0]:new int[]{flag},shape);
        }
        b.setBackground(state);
        LinearLayout.LayoutParams params=new LinearLayout.LayoutParams(-1,-2);
        params.setMargins(0,px(5),0,px(3));
        root.addView(b,params);
        b.setOnClickListener(v->action.run());
    }
    @Override protected void onCreate(Bundle state){
        super.onCreate(state);
        getWindow().setStatusBarColor(0xff140e0e);
        getWindow().setNavigationBarColor(0xff140e0e);
        game=new File(getFilesDir(),"game");
        game.mkdirs();
        iso=new File(game,"God Hand.iso");
        prefs=getPreferences(MODE_PRIVATE);
        for(int i=0;i<2;i++)skin[i]=Math.max(0,Math.min(11,prefs.getInt("skin"+i,skin[i])));
        skipIntro=prefs.getBoolean("skipIntro",false);
        scale=prefs.getInt("scalePercent",100*prefs.getInt("scale",1));
        if(Arrays.binarySearch(SCALES,scale)<0)scale=100;
        vertical=prefs.getBoolean("vertical",true);
        touch=Math.max(0,Math.min(2,prefs.getInt("touchPlayer",0)));
        
        fxaa=prefs.getBoolean("fxaa",false);
        depth=prefs.getBoolean("depth",false);
        filtering=prefs.getInt("filter",1);
        gles=prefs.getBoolean("gles",false);
        ScrollView scroll=new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setBackground(new GradientDrawable(GradientDrawable.Orientation.TL_BR,
                new int[]{0xff411711,0xff1c1211,0xff0c0a0a}));
        LinearLayout row=new LinearLayout(this);
        row.setPadding(px(12),px(6),px(12),px(8));row.setGravity(Gravity.CENTER_VERTICAL);
        scroll.addView(row);main=col(row,11);options=col(row,10);
        getWindow().setDecorFitsSystemWindows(false);
        scroll.setOnApplyWindowInsetsListener((v, insets) -> {
            android.graphics.Insets safe = insets.getInsets(
                    android.view.WindowInsets.Type.systemBars() | android.view.WindowInsets.Type.displayCutout());
            v.setPadding(safe.left, safe.top, safe.right, safe.bottom);
            return insets;
        });
        setContentView(scroll);
    }
    @Override protected void onResume(){
        super.onResume();
        updates.resume();
        getSystemService(android.hardware.input.InputManager.class).registerInputDeviceListener(listener,null);
        // Each launch gets a fresh native process, even after Android's Back button.
        java.util.List<ActivityManager.RunningAppProcessInfo> processes=getSystemService(ActivityManager.class).getRunningAppProcesses();
        if(processes!=null)for(ActivityManager.RunningAppProcessInfo proc:processes)
            if(proc.uid==android.os.Process.myUid()&&proc.processName.equals(getPackageName()+":game"))
                android.os.Process.killProcess(proc.pid);
        refresh();
    }
    @Override protected void onPause(){
        getSystemService(android.hardware.input.InputManager.class).unregisterInputDeviceListener(listener);
        testing=false;
        super.onPause();
    }
    private boolean gamepad(InputDevice p) {
        return p!=null && !p.isVirtual() && (p.supportsSource(InputDevice.SOURCE_GAMEPAD)
            || p.supportsSource(InputDevice.SOURCE_JOYSTICK));
    }
    private List<String> pads(){
        List<String> out=new ArrayList<>();
        for(int id:InputDevice.getDeviceIds()){
            InputDevice p=InputDevice.getDevice(id);
            if(gamepad(p))out.add(p.getName()+"  #"+id+(testing?"  •  "+lastKeys.getOrDefault(id,"Aguardando botão"):""));
        }
        return out;
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e){
        if(testing && gamepad(e.getDevice())){
            if(e.getAction()==KeyEvent.ACTION_DOWN && e.getRepeatCount()==0){
                if(e.getKeyCode()==KeyEvent.KEYCODE_BACK||e.getKeyCode()==KeyEvent.KEYCODE_BUTTON_B){
                    testing=false;refresh();
                }else{
                    lastKeys.put(e.getDeviceId(),KeyEvent.keyCodeToString(e.getKeyCode()).replace("KEYCODE_","").replace("BUTTON_",""));
                    if(testStatus!=null)testStatus.setText(String.join("\n",pads()));
                }
            }
            return true;
        }
        return super.dispatchKeyEvent(e);
    }
    void refreshUpdates(){
        if(updatePanel==null)return;
        updatePanel.removeAllViews();
        if(!updates.version.isEmpty()){
            label(updatePanel,"NOVIDADES   /   "+updates.version,16,GOLD,true);
            label(updatePanel,updates.notes,14,PAPER,false);
            if(!updates.status.isEmpty())label(updatePanel,updates.status,13,GOLD,false);
            if(!updates.busy)button(updatePanel,updates.ready?"INSTALAR":"ATUALIZAR",false,updates::update);
        }
        if(updates.version.isEmpty())label(updatePanel,updates.status,13,MUTED,false);
        if(!updates.busy && updates.version.isEmpty())
            button(updatePanel,"Verificar atualizações",false,updates::check);
    }
    void refresh(){
        main.removeAllViews();options.removeAllViews();
        label(main,"GOD HAND    /    ANDROID   ALPHA "+BuildVersion.ALPHA,14,GOLD,true);
        TextView logo=label(main,"DOUBLE IMPACT",34,PAPER,true);
        logo.setSingleLine();logo.setAutoSizeTextTypeUniformWithConfiguration(17,38,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        logo.setShadowLayer(2f,0,px(2),0xff8c2915);
        label(main,"Morebs   •   Base God Hand Rearmed",13,MUTED,false);
        label(main,padHint(),14,PAPER,false);
        if(preparing){label(options,"Preparando personagens…",18,GOLD,true);options.addView(new ProgressBar(this));return;}
        if(copying.get()){
            label(options,"Importando e verificando a ISO…",18,GOLD,true);
            options.addView(new ProgressBar(this));return;
        }
        updatePanel=new LinearLayout(this);
        updatePanel.setOrientation(LinearLayout.VERTICAL);
        main.addView(updatePanel,new LinearLayout.LayoutParams(-1,-2));
        refreshUpdates();
        if(!message.isEmpty())label(main,message,14,GOLD,false);
        if(iso.isFile())button(main,"INICIAR CO-OP",true,this::start);
        else label(main,"Selecione a ISO americana (SLUS-21503). A cópia ocupa cerca de 1,6 GB no aparelho.",14,MUTED,false);
        button(main,iso.isFile()?"Trocar ISO":"IMPORTAR ISO",!iso.isFile(),()->
            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"),42));
        label(main,"Selecione os personagens no menu do jogo com Y ou Triângulo.",14,MUTED,false);

        List<String> devices=pads();
        label(main,"CONTROLES   /   BLUETOOTH + USB OTG",14,GOLD,true);
        testStatus=label(main,devices.isEmpty()?padHint():String.join("\n",devices),13,PAPER,false);
        button(main,testing?"Sair do teste  •  B":"Testar botões",false,()->{
            testing=!testing;lastKeys.clear();refresh();
        });
        button(options,"Divisão    "+(vertical?"Vertical  •  lado a lado":"Horizontal  •  cima e baixo"),false,()->{vertical=!vertical;save();});
        button(options,"Controles na tela    "+(touch==0?"Desligados":"P"+touch),false,()->{touch=(touch+1)%3;message="";save();});
        button(options,"Pular introdução    "+(skipIntro?"Sim":"Não"),false,()->{
            skipIntro=!skipIntro;prefs.edit().putBoolean("skipIntro",skipIntro).apply();refresh();
        });
        label(options,"DESEMPENHO",17,GOLD,true);
        button(options,"Perfil leve   •   0,75×   /   60 FPS",false,()->{scale=75;gles=false;fxaa=false;depth=false;filtering=1;save();});
        button(options,"Resolução interna    "+scaleLabel(),false,()->{scale=SCALES[(Arrays.binarySearch(SCALES,scale)+1)%SCALES.length];save();});
        label(options,"Jogo a 60 FPS",15,GOLD,true);
        button(options,"Gráficos    "+(gles?"OpenGL ES":"Vulkan • automático"),false,()->{gles=!gles;save();});
        button(options,"Suavização FXAA    "+(fxaa?"Sim":"Não"),false,()->{fxaa=!fxaa;save();});
        button(options,"Filtro anisotrópico    "+filtering+"×",false,()->{filtering=filtering>=8?1:filtering*2;save();});
        button(options,"Profundidade de campo    "+(depth?"Sim":"Não"),false,()->{depth=!depth;save();});
        label(options,"As câmeras alternam a cada quadro. A 60 FPS, cada jogador recebe até 30 imagens por segundo.",13,MUTED,false);
    }
    private void save(){
        prefs.edit().putInt("scalePercent",scale).putBoolean("vertical",vertical).putInt("touchPlayer",touch).remove("fast").putBoolean("gles",gles)
            .putBoolean("fxaa",fxaa).putBoolean("depth",depth).putInt("filter",filtering).apply();
        refresh();
    }
    private void start(){
        if(pads().size()<requiredPads()){message=padHint();refresh();return;}
        if(preparing)return;

        preparing=true;refresh();
        new Thread(()->{
            try(InputStream recipe=getAssets().open("actors.patch")){
                Actors.prepare(getFilesDir(),iso,recipe);
            }catch(Exception e){
                android.util.Log.e("DoubleImpact","Actors",e);
                runOnUiThread(()->{preparing=false;message="Falha ao montar personagens. Confira a ISO USA e o espaço livre.";refresh();});
                return;
            }
            runOnUiThread(()->{
                preparing=false;
                if(!isFinishing()&&!isDestroyed()&&hasWindowFocus()&&pads().size()>=requiredPads())launch();
                else refresh();
            });
        },"PrepareActors").start();
    }
    private void launch(){
        File saves=new File(getFilesDir(),"coop");
        if(!saves.isDirectory() && !saves.mkdirs()){message="Não foi possível preparar os saves do co-op.";refresh();return;}
        Rect panel=getWindowManager().getCurrentWindowMetrics().getBounds();
        String[] env={"GHR_LOCAL_COOP=1","DI_FILL=1","DI_TOUCH="+touch,"KAMITE_ASPECT="+panel.width()+":"+panel.height(),
            "KAMITE_UNLOCK_HARD=1","KAMITE_SKIP_INTRO="+(skipIntro?"1":"0"),
            "DI_P1="+skin[0],"DI_P2="+skin[1],"GHR_SPLIT=1","KAMITE_CHARACTER=gene","KAMITE_MC_DIR="+saves.getAbsolutePath(),
            "KAMITE_QUICK_STATE="+new File(saves,"quick.state").getAbsolutePath(),
            "KAMITE_INTERNAL_RESOLUTION="+Float.toString(scale/100f),"KAMITE_FPS60=1",
            "KAMITE_GRAPHICS_API="+(gles?"gles":"vulkan"),"KAMITE_DEPTH_OF_FIELD="+(depth?"1":"0"),
            "KAMITE_ISO_PREFETCH=0","KAMITE_ANTI_ALIASING="+(fxaa?"1":"0"),
            "KAMITE_ANISOTROPY="+filtering,"KAMITE_TEXTURE_PRECACHE=0"};
        ActivityManager manager=getSystemService(ActivityManager.class);
        ActivityManager.MemoryInfo ram=new ActivityManager.MemoryInfo();
        manager.getMemoryInfo(ram);
        if(manager.isLowRamDevice() || ram.lowMemory || ram.totalMem<=6500L*1024*1024){
            env=Arrays.copyOf(env,env.length+1);
            env[env.length-1]="DI_SMALL_RAM=1";
        }
        if(vertical){
            env=Arrays.copyOf(env,env.length+1);
            env[env.length-1]="DI_VERTICAL=1";
        }
        startActivity(new Intent(this,GHRActivity.class)
            .putExtra("touch",touch!=0)
            .putExtra(GHRActivity.ARGUMENTS,new String[]{"--iso",iso.getAbsolutePath()})
            .putExtra(GHRActivity.VARIABLES,env));
    }
    @Override protected void onActivityResult(int request,int result,Intent data){
        super.onActivityResult(request,result,data);
        if(request!=42||result!=RESULT_OK||data==null||data.getData()==null||!copying.compareAndSet(false,true))return;
        Uri uri=data.getData();message="";refresh();
        new Thread(()->{
            File tmp=new File(game,"disc.part");
            String notice="ISO americana verificada.";
            try(InputStream in=getContentResolver().openInputStream(uri)){
                if(in==null)throw new IOException();
                try(OutputStream os=new FileOutputStream(tmp)){
                    byte[] buf=new byte[512*1024];
                    int n;while((n=in.read(buf))!=-1)os.write(buf,0,n);
                }
                Disc.check(tmp);
                Files.move(tmp.toPath(),iso.toPath(),StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
            }catch(IOException|SecurityException e){
                tmp.delete();notice="Falha na importação. Confira o espaço livre e a ISO USA (SLUS-21503).";
            }
            final String status=notice;
            runOnUiThread(()->{copying.set(false);if(!isFinishing()&&!isDestroyed()){message=status;refresh();}});
        },"ImportDisc").start();
    }
}
