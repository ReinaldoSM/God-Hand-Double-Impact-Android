package io.github.morebs.doubleimpact.test;

import android.net.ConnectivityManager;
import android.content.*;
import android.content.pm.*;
import android.net.Uri;
import android.provider.Settings;
import java.io.*;
import java.net.*;

import java.security.MessageDigest;
import java.util.*;
import org.json.JSONObject;

// Android releases are independent of the desktop updater.
final class Updates {
    static final String REPO="ReinaldoSM/God-Hand-Double-Impact-Android";
    static final String FEED="https://raw.githubusercontent.com/"+REPO+"/main/latest-v2.json";
    static final String RELEASES="https://github.com/"+REPO+"/releases/download/";
    final TestActivity app;
    String notes="",version="",status="",digest,url;
    long code,size;
    boolean busy,ready,waiting;
    long lastCheck=-60000;
    Updates(TestActivity app){this.app=app;}
    static File file(Context c){return new File(c.getCacheDir(),"update.apk");}
    private static InputStream read(String url)throws IOException{
        URLConnection c=new URL(url).openConnection();
        c.setConnectTimeout(10000);c.setReadTimeout(30000);c.setUseCaches(false);
        c.setRequestProperty("User-Agent","DoubleImpact-Android");
        if(url.startsWith("https://api.github.com/"))
            c.setRequestProperty("Accept","application/vnd.github.raw+json");
        return c.getInputStream();
    }
    private void ui(Runnable action){
        app.runOnUiThread(()->{if(!app.isDestroyed()&&!app.isFinishing()){action.run();app.refreshUpdates();}});
    }
    void resume(){
        if(waiting){
            waiting=false;
            if(ready && app.getPackageManager().canRequestPackageInstalls())install();
            return;
        }
        if(!busy && android.os.SystemClock.elapsedRealtime()-lastCheck>=60000)check(false);
    }
    private JSONObject manifest(String endpoint)throws Exception{
        try(InputStream in=read(endpoint)){
            ByteArrayOutputStream data=new ByteArrayOutputStream();
            byte[] buf=new byte[4096];
            for(int n;(n=in.read(buf))!=-1;){
                if(data.size()+n>32768)throw new IOException();
                data.write(buf,0,n);
            }
            return new JSONObject(data.toString("UTF-8"));
        }
    }
    void check(){check(true);}
    private JSONObject latest(long installed,boolean manual)throws Exception{
        String nonce=UUID.randomUUID().toString();
        JSONObject primary=null;
        try{
            primary=manifest(FEED+"?check="+nonce);
            long found=primary.getLong("versionCode");
            if(found>installed || (!manual && found==installed))return primary;
        }catch(Exception unavailable){primary=null;}
        JSONObject second=manifest("https://api.github.com/repos/"+REPO+
                "/contents/latest-v2.json?ref=main&check="+nonce);
        if(primary!=null && primary.getLong("versionCode")>second.getLong("versionCode"))return primary;
        return second;
    }
    private void check(boolean manual){
        if(busy)return;
        lastCheck=android.os.SystemClock.elapsedRealtime();
        busy=true;
        ready=false;
        version="";
        status="Verificando atualizações…";
        app.refreshUpdates();
        new Thread(()->{
            try{
                PackageInfo self=app.getPackageManager().getPackageInfo(app.getPackageName(),0);
                long installed=self.getLongVersionCode();
                JSONObject j=latest(installed,manual);
                code=j.getLong("versionCode");
                if(code<=installed){
                    String remote=j.getString("version");
                    String result=code==installed ? remote+" em dia." :
                        "Canal em "+remote+". Sua versão é mais recente.";
                    if(code==installed)file(app).delete();
                    ui(()->{busy=false;status=result;});
                    return;
                }
                String tag=j.getString("tag"),asset=j.getString("apk");
                digest=j.getString("sha256");size=j.getLong("size");
                if(!tag.matches("[a-zA-Z0-9][a-zA-Z0-9._-]*")||!asset.matches("Double-Impact-Android-[a-zA-Z0-9._-]+[.]apk")||
                    !digest.matches("[0-9a-f]{64}")||size<1||size>300000000)throw new IOException();
                url=RELEASES+tag+"/"+asset;
                String title=j.getString("version"),news=j.getString("notes");
                ui(()->{
                    busy=false;version=title;notes=news;
                    boolean automatic=false;
                    try{automatic=!app.getSystemService(ConnectivityManager.class).isActiveNetworkMetered();}
                    catch(RuntimeException ignored){}
                    fetch(automatic);
                });
            }catch(Exception offline){
                ui(()->{busy=false;status="Não foi possível verificar atualizações. Tente novamente.";});
            }
        },"AndroidUpdates").start();
    }
    private boolean matches(File f)throws Exception{
        if(!f.isFile()||f.length()!=size)return false;
        MessageDigest hash=MessageDigest.getInstance("SHA-256");
        try(InputStream in=new FileInputStream(f)){
            byte[] buf=new byte[65536];
            for(int n;(n=in.read(buf))!=-1;)hash.update(buf,0,n);
        }
        StringBuilder hex=new StringBuilder();
        for(byte v:hash.digest())hex.append(String.format(Locale.ROOT,"%02x",v&255));
        return digest.equals(hex.toString());
    }
    void update(){
        if(busy)return;
        if(ready && file(app).isFile()){install();return;}
        ready=false;
        fetch(true);
    }
    private void fetch(boolean download){
        busy=true;
        status="Verificando pacote…";app.refreshUpdates();
        new Thread(()->{
            File f=file(app),part=null;
            try{
                if(!matches(f)){
                    if(!download){
                        ui(()->{busy=false;status="Rede limitada. Toque para baixar ("+((size+999999)/1000000)+" MB).";});
                        return;
                    }
                    ui(()->status="Baixando atualização ("+((size+999999)/1000000)+" MB)…");
                    part=File.createTempFile("di-update-", ".apk", app.getCacheDir());
                    try(InputStream in=read(url);FileOutputStream out=new FileOutputStream(part)){
                        byte[] buf=new byte[65536];long written=0;
                        for(int n;(n=in.read(buf))!=-1;){
                            if((written+=n)>size)throw new IOException();
                            out.write(buf,0,n);
                        }
                    }
                    if(!matches(part))throw new IOException();
                }
                PackageManager pm=app.getPackageManager();
                PackageInfo here=pm.getPackageInfo(app.getPackageName(),PackageManager.GET_SIGNING_CERTIFICATES);
                PackageInfo next=pm.getPackageArchiveInfo((part==null?f:part).getPath(),PackageManager.GET_SIGNING_CERTIFICATES);
                if(next==null||!here.packageName.equals(next.packageName)||next.getLongVersionCode()!=code||
                   code<=here.getLongVersionCode()||!trusted(here.signingInfo,next.signingInfo))throw new SecurityException();
                if(part!=null && !part.renameTo(f))throw new IOException();
                ui(()->{busy=false;ready=true;status="Atualização verificada. Toque em Instalar.";});
            }catch(Exception e){

                ui(()->{busy=false;status="Falha no download ou na verificação. Tente novamente.";});
            }
        finally{if(part!=null)part.delete();}
        },"AndroidPackage").start();
    }
    private static final String LEGACY="0bc77bc40de4cc0b291d230fcd34f4ffeb816cd361f296f92aec41f49816f4e8";
    private static final String PRODUCTION="aaeb4a3ce414372c12d8c837ceb2c631413d511bef21bbe2cf5fad4978dfb216";
    private static String fingerprint(Signature signer)throws Exception{
        byte[] hash=MessageDigest.getInstance("SHA-256").digest(signer.toByteArray());
        StringBuilder hex=new StringBuilder();
        for(byte v:hash)hex.append(String.format(Locale.ROOT,"%02x",v&255));
        return hex.toString();
    }
    // Alpha 07 is the legacy-signed bridge. Never accept a reverse rotation.
    private static boolean trusted(SigningInfo here,SigningInfo next)throws Exception{
        if(here==null||next==null||here.hasMultipleSigners()||next.hasMultipleSigners())return false;
        Signature[] current=here.getApkContentsSigners(),candidate=next.getApkContentsSigners();
        if(current==null||candidate==null||current.length!=1||candidate.length!=1)return false;
        if(Arrays.equals(current,candidate))return true;
        if(!LEGACY.equals(fingerprint(current[0]))||!PRODUCTION.equals(fingerprint(candidate[0])))return false;
        Signature[] chain=next.getSigningCertificateHistory();
        return chain!=null && chain.length==2 && chain[0].equals(current[0]) && chain[1].equals(candidate[0]);
    }
    void install(){
        try{
            if(!app.getPackageManager().canRequestPackageInstalls()){
                status="Após autorizar a instalação, volte e toque em Instalar.";app.refreshUpdates();
                app.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,Uri.parse("package:"+app.getPackageName())));
                return;
            }
            app.startActivity(new Intent(Intent.ACTION_VIEW).setDataAndType(
                Uri.parse("content://"+app.getPackageName()+".update/update.apk"),UpdateProvider.MIME)
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
        }catch(Exception e){waiting=false;status="Não foi possível abrir o instalador do Android.";app.refreshUpdates();}
    }
}
