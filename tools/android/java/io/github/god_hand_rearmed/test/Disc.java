// Double Impact Android | Morebs | GPL-3.0
package io.github.morebs.doubleimpact.test;

import java.io.*;
import java.nio.*;
import java.nio.charset.StandardCharsets;
import java.security.*;

final class Disc {
    // Same USA boot executable as Rearmed's DISC_HASHES.md. The engine verifies it again.
    static void check(File image) throws IOException {
        try (RandomAccessFile f=new RandomAccessFile(image,"r")) {
            byte[] block=new byte[2048];
            f.seek(16*2048);
            f.readFully(block);
            if(!"CD001".equals(new String(block,1,5,StandardCharsets.US_ASCII)))throw new IOException();
            ByteBuffer b=ByteBuffer.wrap(block).order(ByteOrder.LITTLE_ENDIAN);
            long root=Integer.toUnsignedLong(b.getInt(158))*2048L;
            int length=b.getInt(166);
            if(length<34||length>1024*1024||root+length>f.length())throw new IOException();
            for(int off=0;off<length;off+=2048){
                f.seek(root+off);
                f.readFully(block);
                for(int j=0;j+34<=Math.min(2048,length-off);){
                    int n=block[j]&255;
                    if(n==0) break;
                    if(n<34||j+n>2048)throw new IOException();
                    int k=block[j+32]&255;
                    if(k+33>n)throw new IOException();
                    String file=new String(block,j+33,k,StandardCharsets.US_ASCII);
                    if(file.equals("SLUS_215.03;1")||file.equals("SLUS_215.03")){
                        long start=Integer.toUnsignedLong(b.getInt(j+2))*2048L;
                        if(b.getInt(j+10)!=3607008 || start+3607008L>f.length())throw new IOException();
                        f.seek(start);
                        MessageDigest hash;
                        try{hash=MessageDigest.getInstance("SHA-256");}catch(NoSuchAlgorithmException e){throw new IOException(e);}
                        for(int left=3607008;left>0;left-=block.length){
                            int count=Math.min(block.length,left);
                            f.readFully(block,0,count);hash.update(block,0,count);
                        }
                        StringBuilder sum=new StringBuilder();
                        for(byte v:hash.digest())sum.append(String.format(java.util.Locale.ROOT,"%02X",v&255));
                        if(!sum.toString().equals("1742F95BEF65BDB2AA57B7A77DF4AC7619A092E9646E1EA325BC32EC8A64F3CD"))throw new IOException();
                        return;
                    }
                    j+=n;
                }
            }
            throw new IOException();
        }
    }
}
