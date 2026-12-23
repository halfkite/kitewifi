package com.halfkite.kwifi;

import android.content.*;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileNotFoundException;

/** Grants the system installer read access to a single verified APK, never the cache directory. */
public final class UpdateProvider extends ContentProvider {
    static final String MIME="application/vnd.android.package-archive";
    static Uri uri(Context context){
        return Uri.parse("content://"+context.getPackageName()+".updates/kitewifi.apk");
    }
    @Override public boolean onCreate(){return true;}
    @Override public String getType(Uri uri){return uri(getContext()).equals(uri)?MIME:null;}
    @Override public ParcelFileDescriptor openFile(Uri uri,String mode) throws FileNotFoundException {
        if(!"r".equals(mode) || getType(uri)==null)throw new FileNotFoundException();
        return ParcelFileDescriptor.open(Updater.apk(getContext()),ParcelFileDescriptor.MODE_READ_ONLY);
    }
    @Override public Cursor query(Uri uri,String[] projection,String selection,String[] args,String order){
        if(getType(uri)==null)throw new IllegalArgumentException("Unknown file");
        File file=Updater.apk(getContext());
        String[] columns=projection==null?new String[]{OpenableColumns.DISPLAY_NAME,OpenableColumns.SIZE}:projection;
        MatrixCursor result=new MatrixCursor(columns);
        MatrixCursor.RowBuilder row=result.newRow();
        for(String key:columns){
            if(OpenableColumns.DISPLAY_NAME.equals(key))row.add(file.getName());
            else if(OpenableColumns.SIZE.equals(key))row.add(file.length());
            else row.add(null);
        }
        return result;
    }
    @Override public Uri insert(Uri uri,ContentValues values){throw new UnsupportedOperationException();}
    @Override public int delete(Uri uri,String filter,String[] args){throw new UnsupportedOperationException();}
    @Override public int update(Uri uri,ContentValues values,String filter,String[] args){throw new UnsupportedOperationException();}
}
