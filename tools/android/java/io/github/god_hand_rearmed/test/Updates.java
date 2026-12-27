package io.github.morebs.doubleimpact.test;

import android.app.Activity;
import android.content.*;
import android.content.pm.*;
import android.net.Uri;
import android.provider.Settings;
import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.*;
import org.json.JSONObject;

// Android releases are independent of the desktop updater.
final class Updates {
    static final String REPO="ReinaldoSM/God-Hand-Double-Impact-Android";
    static final String FEED="https://raw.githubusercontent.com/"+REPO+"/main/latest.json";
    static final String RELEASES="https://github.com/"+REPO+"/releases/download/";
    final TestActivity app;
    String notes="",version="",status="",digest,url;
    long code,size;
    boolean busy,ready;
    Updates(TestActivity app){this.app=app;}
    static File file(Context c){return new File(c.getCacheDir(),"update.apk");}
    private static InputStream read(String url)throws IOException{
        URLConnection c=new URL(url).openConnection();
        c.setConnectTimeout(10000);c.setReadTimeout(30000);c.setUseCaches(false);
        c.setRequestProperty("User-Agent","DoubleImpact-Android");
        return c.getInputStream();
    }
    private void ui(Runnable action){
        app.runOnUiThread(()->{if(!app.isDestroyed()&&!app.isFinishing()){action.run();app.refresh();}});
    }
    void check(){
        new Thread(()->{
            try(InputStream in=read(FEED)){
                ByteArrayOutputStream data=new ByteArrayOutputStream();
                byte[] b=new byte[4096];
                for(int n;(n=in.read(b))!=-1;){
                    if(data.size()+n>32768)return;
                    data.write(b,0,n);
                }
                JSONObject j=new JSONObject(data.toString("UTF-8"));
                PackageInfo self=app.getPackageManager().getPackageInfo(app.getPackageName(),0);
                code=j.getLong("versionCode");
                if(code<=self.getLongVersionCode())return;
                String tag=j.getString("tag"),asset=j.getString("apk");
                digest=j.getString("sha256");size=j.getLong("size");
                if(!tag.matches("[a-zA-Z0-9._-]+")||!asset.matches("Double-Impact-Android-[a-zA-Z0-9._-]+[.]apk")||
                    !digest.matches("[0-9a-f]{64}")||size<1||size>300000000)return;
                url=RELEASES+tag+"/"+asset;
                String title=j.getString("version"),news=j.getString("notes");
                ui(()->{version=title;notes=news;});
            }catch(Exception ignored){ /* Offline play always remains available. */ }
        },"AndroidUpdates").start();
    }
    void update(){
        if(busy)return;
        if(ready){install();return;}
        busy=true;status="Baixando atualização…";app.refresh();
        new Thread(()->{
            File f=file(app);
            try{
                MessageDigest hash=MessageDigest.getInstance("SHA-256");
                try(InputStream in=read(url);FileOutputStream out=new FileOutputStream(f)){
                    byte[] buf=new byte[65536];long written=0;
                    for(int n;(n=in.read(buf))!=-1;){
                        if((written+=n)>size)throw new IOException();
                        hash.update(buf,0,n);out.write(buf,0,n);
                    }
                    if(written!=size)throw new IOException();
                }
                StringBuilder hex=new StringBuilder();
                for(byte v:hash.digest())hex.append(String.format(Locale.ROOT,"%02x",v&255));
                if(!digest.equals(hex.toString()))throw new IOException();
                PackageManager pm=app.getPackageManager();
                PackageInfo here=pm.getPackageInfo(app.getPackageName(),PackageManager.GET_SIGNING_CERTIFICATES);
                PackageInfo next=pm.getPackageArchiveInfo(f.getPath(),PackageManager.GET_SIGNING_CERTIFICATES);
                if(next==null||!here.packageName.equals(next.packageName)||next.getLongVersionCode()!=code||
                   code<=here.getLongVersionCode()||!Arrays.equals(here.signingInfo.getApkContentsSigners(),
                   next.signingInfo.getApkContentsSigners()))throw new SecurityException();
                ui(()->{busy=false;ready=true;status="APK verificado.";if(app.hasWindowFocus())install();});
            }catch(Exception e){
                f.delete();
                ui(()->{busy=false;status="Falha no download ou na verificação. Tente novamente.";});
            }
        },"AndroidPackage").start();
    }
    void install(){
        try{
            if(!app.getPackageManager().canRequestPackageInstalls()){
                status="Após autorizar a instalação, volte e toque em Instalar.";app.refresh();
                app.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,Uri.parse("package:"+app.getPackageName())));
                return;
            }
            app.startActivity(new Intent(Intent.ACTION_VIEW).setDataAndType(
                Uri.parse("content://"+app.getPackageName()+".update/update.apk"),UpdateProvider.MIME)
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
        }catch(Exception e){status="Não foi possível abrir o instalador do Android.";app.refresh();}
    }
}
