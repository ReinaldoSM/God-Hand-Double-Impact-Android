package io.github.morebs.doubleimpact.test;
import java.io.*;
import java.nio.file.*;
import java.security.*;
import java.util.*;
import java.util.zip.GZIPInputStream;

// Double Impact Android. Rebuild the roster locally from the user's US disc.
final class Actors {
    private static int number(DataInputStream in)throws IOException {
        return Integer.reverseBytes(in.readInt());
    }
    static void prepare(File home,File iso,InputStream recipe)throws IOException,GeneralSecurityException {
        MessageDigest hash=MessageDigest.getInstance("SHA-256");
        try(DataInputStream in=new DataInputStream(new BufferedInputStream(new GZIPInputStream(recipe)));
            RandomAccessFile disc=new RandomAccessFile(iso,"r")){
            int count=number(in);
            if(count!=12)throw new IOException("Invalid actor recipe");
            byte[] base=new byte[21117184],expected=new byte[32];
            int length=0;
            for(int i=0;i<count;i++){
                long pos=Long.reverseBytes(in.readLong());
                int size=number(in);
                in.readFully(expected);
                if(size<=0||size>base.length-length)throw new IOException("Disc entry size");
                disc.seek(pos);disc.readFully(base,length,size);
                hash.update(base,length,size);
                if(!MessageDigest.isEqual(expected,hash.digest()))throw new IOException("ISO mismatch "+i);
                length+=size;
            }
            for(int id=5;id<=13;id++){
                int size=number(in);
                if(id==12?size!=162816:size<1500000||size>3000000)throw new IOException("Model size");
                in.readFully(expected);
                byte[] model=new byte[size];
                for(int at=0;at<size;){
                    int src=number(in),n=number(in),len=Math.abs(n);
                    if(len<=0||len>size-at||src<0||src>length-len)throw new IOException("Model range");
                    if(n>0)System.arraycopy(base,src,model,at,len);
                    else{
                        in.readFully(model,at,len);
                        for(int k=0;k<len;k++)model[at+k]^=base[src+k];
                    }
                    at+=len;
                }
                if(!MessageDigest.isEqual(expected,hash.digest(model)))throw new IOException("Invalid model "+id);

                if(id==6)continue; // The final entry supplies Shannon with the new gestures.
                File target=new File(home,"actor"+(id==13?6:id)+".dat");
                if(target.length()==size && MessageDigest.isEqual(expected,hash.digest(Files.readAllBytes(target.toPath()))))continue;
                Path temp=new File(home,"actor.tmp").toPath();
                Files.write(temp,model);
                Files.move(temp,target.toPath(),StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
            }
        }
    }
}
