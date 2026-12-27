package io.github.morebs.doubleimpact.test;
import android.content.*;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.database.*;
import android.provider.OpenableColumns;
import java.io.*;

public final class UpdateProvider extends ContentProvider {
    static final String MIME="application/vnd.android.package-archive";
    public boolean onCreate(){return true;}
    public String getType(Uri u){return MIME;}
    public ParcelFileDescriptor openFile(Uri u,String mode)throws FileNotFoundException{
        if(!"/update.apk".equals(u.getPath())||!"r".equals(mode))throw new FileNotFoundException();
        return ParcelFileDescriptor.open(Updates.file(getContext()),ParcelFileDescriptor.MODE_READ_ONLY);
    }
    public Cursor query(Uri u,String[] cols,String s,String[] args,String order){
        if(cols==null)cols=new String[]{OpenableColumns.DISPLAY_NAME,OpenableColumns.SIZE};
        MatrixCursor c=new MatrixCursor(cols);
        MatrixCursor.RowBuilder row=c.newRow();
        for(String key:cols)row.add(OpenableColumns.DISPLAY_NAME.equals(key)?"update.apk":
            OpenableColumns.SIZE.equals(key)?Updates.file(getContext()).length():null);
        return c;
    }
    public Uri insert(Uri u,ContentValues v){throw new UnsupportedOperationException();}
    public int update(Uri u,ContentValues v,String s,String[] args){throw new UnsupportedOperationException();}
    public int delete(Uri u,String s,String[] args){throw new UnsupportedOperationException();}
}
