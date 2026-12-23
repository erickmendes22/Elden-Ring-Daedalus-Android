package com.daedalus.eldenring;
import java.io.*;
import java.nio.*;
import java.util.*;
/** Optional local integration test: points to a user-owned, prepared 01.00 guest. */
public final class TestElden160Self {
    static Map<Long,byte[]> parse(byte[] data) {
        if(data==null)throw new AssertionError(PatchRecipe.eldenFailure);
        ByteBuffer b=ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
        if(b.getLong()!=0x3248435441504242L || b.getLong()!=0x400000)throw new AssertionError();
        long n=b.getLong(); Map<Long,byte[]> out=new HashMap<>();
        for(long i=0;i<n;i++){
            long offset=b.getLong(); byte[] value=new byte[Math.toIntExact(b.getLong())];
            b.get(value); if(out.put(offset,value)!=null)throw new AssertionError();
        }
        if(b.hasRemaining())throw new AssertionError();
        return out;
    }
    public static void main(String[] args) {
        File exe=new File(args[0]), boot=new File(args[1],"boot-linked.bin");
        var base=EnumSet.of(PatchRecipe.EldenEffect.DOF,PatchRecipe.EldenEffect.BLOOM,
            PatchRecipe.EldenEffect.SSAO,PatchRecipe.EldenEffect.DECALS,PatchRecipe.EldenEffect.DYNAMIC_SHADOWS);
        var all=EnumSet.copyOf(base); all.add(PatchRecipe.EldenEffect.MOTION_BLUR_OFF);
        all.add(PatchRecipe.EldenEffect.REFLECTION_FLAGS_OFF);
        all.add(PatchRecipe.EldenEffect.VOLUMETRIC_FLAGS_OFF);
        all.add(PatchRecipe.EldenEffect.WATER_INTERACTION_OFF);
        if(!"Elden Ring Gr 1.0.0".equals(EldenGrass.verifyPrepared(exe,new File(args[1]))))
            throw new AssertionError(PatchRecipe.eldenFailure);
        for(String size:PatchRecipe.ELDEN_RESOLUTIONS){
            String[] xy=size.split("x"); int w=Integer.parseInt(xy[0]), h=Integer.parseInt(xy[1]);
            for(boolean fps:new boolean[]{false,true}){
                List<String> oldLabels=new ArrayList<>(), newLabels=new ArrayList<>();
                var old=parse(EldenGrass.recipe(exe,boot,w,h,fps,base,2048,oldLabels));
                var newer=parse(EldenGrass.recipe(exe,boot,w,h,fps,all,2048,newLabels));
                if(newer.size()!=old.size()+7)throw new AssertionError();
                for(var e:old.entrySet()){
                    if(!Arrays.equals(e.getValue(),newer.get(e.getKey())))throw new AssertionError();
                }
                if(!newLabels.contains(PatchRecipe.EldenEffect.MOTION_BLUR_OFF.label)||
                   !newLabels.contains(PatchRecipe.EldenEffect.REFLECTION_FLAGS_OFF.label)||
                   !newLabels.contains(PatchRecipe.EldenEffect.VOLUMETRIC_FLAGS_OFF.label)||
                   !newLabels.contains(PatchRecipe.EldenEffect.WATER_INTERACTION_OFF.label))throw new AssertionError();
            }
        }
        System.out.println("PASS all 10 resolution/fps combinations, combined EBOOT recipes preserve previous writes");
    }
}
