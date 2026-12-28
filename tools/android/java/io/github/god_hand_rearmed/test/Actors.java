package io.github.morebs.doubleimpact.test;
import java.io.*;
import java.nio.file.*;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.security.*;
import java.util.*;
import java.util.zip.GZIPInputStream;

// Double Impact Android. Rebuild the roster locally from the user's US disc.
final class Actors {
    private static int number(DataInputStream in)throws IOException {
        return Integer.reverseBytes(in.readInt());
    }
    private static boolean verify(DataInput in,int size,byte[] scratch,MessageDigest hash,byte[] expected)throws IOException {
        while(size>0){
            int n=Math.min(size,scratch.length);
            in.readFully(scratch,0,n);
            hash.update(scratch,0,n);
            size-=n;
        }
        return MessageDigest.isEqual(expected,hash.digest());
    }
    static void prepare(File home,File iso,InputStream recipe)throws IOException,GeneralSecurityException {
        MessageDigest hash=MessageDigest.getInstance("SHA-256");
        try(DataInputStream in=new DataInputStream(new BufferedInputStream(new GZIPInputStream(recipe)));
            RandomAccessFile disc=new RandomAccessFile(iso,"r")){
            int count=number(in);
            if(count!=12)throw new IOException("Invalid actor recipe");
            byte[] scratch=new byte[65536],expected=new byte[32],model=null;
            long[] offsets=new long[count];
            int[] starts=new int[count+1];
            ByteBuffer[] entries=new ByteBuffer[count];
            int length=0;
            for(int i=0;i<count;i++){
                long pos=Long.reverseBytes(in.readLong());
                int size=number(in);
                in.readFully(expected);
                if(size<=0||size>21117184-length)throw new IOException("Disc entry size");
                offsets[i]=pos;
                starts[i+1]=length+size;
                disc.seek(pos);
                if(!verify(disc,size,scratch,hash,expected))throw new IOException("ISO mismatch "+i);
                length+=size;
            }
            for(int id=5;id<=13;id++){
                int size=number(in);
                if(id==12?size!=162816:size<1500000||size>3000000)throw new IOException("Model size");
                in.readFully(expected);
                File target=new File(home,"actor"+(id==13?6:id)+".dat");
                boolean skip=id==6; // replaced by entry 13
                if(!skip && target.length()==size){
                    try(DataInputStream cached=new DataInputStream(new FileInputStream(target))){
                        skip=verify(cached,size,scratch,hash,expected);
                    }
                }
                if(!skip && model==null)model=new byte[3000000];
                for(int at=0;at<size;){
                    int src=number(in),n=number(in),len=Math.abs(n);
                    if(len<=0||len>size-at||src<0||src>length-len)throw new IOException("Model range");
                    if(skip){
                        if(n<0)for(int left=len;left>0;left-=scratch.length)
                            in.readFully(scratch,0,Math.min(left,scratch.length));
                    }else{
                        int entry=0;
                        while(src>=starts[entry+1])entry++;
                        for(int done=0;done<len;entry++){
                            if(entries[entry]==null)entries[entry]=disc.getChannel().map(
                                FileChannel.MapMode.READ_ONLY,offsets[entry],starts[entry+1]-starts[entry]);
                            int part=Math.min(len-done,starts[entry+1]-src-done);
                            entries[entry].position(src+done-starts[entry]);
                            entries[entry].get(model,at+done,part);
                            done+=part;
                        }
                        if(n<0)for(int done=0;done<len;){
                            int part=Math.min(len-done,scratch.length);
                            in.readFully(scratch,0,part);
                            for(int k=0;k<part;k++)model[at+done+k]^=scratch[k];
                            done+=part;
                        }
                    }
                    at+=len;
                }
                if(skip)continue;
                hash.update(model,0,size);
                if(!MessageDigest.isEqual(expected,hash.digest()))throw new IOException("Invalid model "+id);
                Path temp=new File(home,"actor.tmp").toPath();
                try(OutputStream out=Files.newOutputStream(temp)){out.write(model,0,size);}
                Files.move(temp,target.toPath(),StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
            }
        }
    }
}
