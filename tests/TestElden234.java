package com.daedalus.eldenring;
import java.io.*;
import java.nio.*;
import java.nio.file.*;
import java.util.*;

public class TestElden234 {
    static byte[] patch() {
        return ByteBuffer.allocate(45).order(ByteOrder.LITTLE_ENDIAN)
            .put("BBPATCH2".getBytes(java.nio.charset.StandardCharsets.US_ASCII))
            .putLong(0x400000).putLong(1).putLong(0x01f04054-0x400000).putLong(5)
            .put((byte)0xb8).putInt(2048).array();
    }
    static void reject(File dir,String name) throws Exception {
        try { EldenDriver.validate(dir,name); throw new AssertionError(name); }
        catch (IOException expected) {}
    }
    public static void main(String[] args) throws Exception {
        for (boolean update : new boolean[]{false,true}) {
            String version = update ? "Elden Ring Gr 1.17.0" : "Elden Ring Gr 1.0.0";
            List<String> generated = new ArrayList<>();
            PatchRecipe.addEldenLabels(generated, update);
            if (!generated.equals(List.of(version, "pool guard")) ||
                    !version.equals(PatchRecipe.preparedVersion(generated.get(0))))
                throw new AssertionError(generated);
            for (String value : List.of(version, version + " · pool guard", version + "\n"))
                if (!version.equals(PatchRecipe.preparedVersion(value))) throw new AssertionError(value);
        }
        for (String invalid : new String[]{null, "", "Elden Ring Gr 1.0.0x",
                "Elden Ring Gr 1.0.0 · pool guard extra", "Elden Ring Gr 1.18.0", "pool guard"})
            if (PatchRecipe.preparedVersion(invalid) != null) throw new AssertionError(invalid);
        List<String> sizes=List.of("1920x1080","1280x720","960x540","854x480","640x360");
        if (!PatchRecipe.ELDEN_RESOLUTIONS.equals(sizes)) throw new AssertionError();
        for (String size:sizes) {
            if (!size.equals(PatchRecipe.eldenResolution(size))) throw new AssertionError(size);
            String label=size.split("x")[1]+"p · "+size.replace('x','×');
            if (!label.equals(PatchRecipe.eldenResolutionLabel(size))) throw new AssertionError(label);
        }
        for (String old:new String[]{null,"","1152x648","1024x576","896x504","768x432"})
            if (!"1280x720".equals(PatchRecipe.eldenResolution(old))) throw new AssertionError(old);
        for (PatchRecipe.EldenEffect effect:PatchRecipe.EldenEffect.values())
            if ("elden_patch_one_shadow_cascade".equals(effect.preference) ||
                "elden_patch_volumetric_flags_off".equals(effect.preference)) throw new AssertionError();
        for (var option : List.of(PatchRecipe.EldenEffect.MOTION_BLUR_OFF,
                PatchRecipe.EldenEffect.REFLECTION_FLAGS_OFF,
                PatchRecipe.EldenEffect.WATER_INTERACTION_OFF)) {
            if (!option.supports(false) || option.supports(true)) throw new AssertionError(option);
        }
        if (EldenGrass.normalize(1024)!=0 || EldenGrass.setLimit(patch(),1024))
            throw new AssertionError("Rejected grass reduction must not be restored");
        if(!EldenGrass.LEVELS.equals(List.of(0,2048))) throw new AssertionError();
        var effects=EnumSet.of(PatchRecipe.EldenEffect.DOF,PatchRecipe.EldenEffect.GRASS_LIMIT);
        var original=EldenGrass.selectEffects(effects,EldenGrass.ORIGINAL);
        if(!original.equals(EnumSet.of(PatchRecipe.EldenEffect.DOF)) ||
           !EldenGrass.selectEffects(original,2048).equals(effects)) throw new AssertionError();
        for(long address:new long[]{PatchRecipe.GRASS_100,PatchRecipe.GRASS_117}) {
            int n=2048;
            byte[] p=patch();
            ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN).putLong(24,address-0x400000);
            byte[] before=p.clone();
            if(!EldenGrass.setLimit(p,n)||ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN).getInt(41)!=n||
               !Arrays.equals(Arrays.copyOf(p,41),Arrays.copyOf(before,41))) throw new AssertionError();
        }
        for(int n:new int[]{-1,0,1,4096,16384,8192}) if(EldenGrass.setLimit(patch(),n)) throw new AssertionError();
        for(int n:new int[]{-1,0,16384,4096,8192,2048})
            if (EldenGrass.normalize(n)!=(n==2048 ? 2048 : 0)) throw new AssertionError();
        for(int i:new int[]{0,8,16,24,32,40,41}){
            byte[] p=patch(); p[i]^=1;
            if(EldenGrass.setLimit(p,2048)) throw new AssertionError(i);
        }
        for(int len=0;len<45;len++) if(EldenGrass.setLimit(Arrays.copyOf(patch(),len),2048)) throw new AssertionError();
        String directory="Turnip_V41_Elden_Ring_ER23", label="TURNIP ELDEN RING";
        String v="ER23", library="libvulkan_freedreno.so";
        if (!directory.equals(EldenDriver.bundledDirectory(directory,label,v,library)))
            throw new AssertionError("Public label must not become the installation directory");
        for (String[] invalid:List.of(new String[]{"TURNIP_ELDEN_RING",label,v,library},
                new String[]{directory,"Turnip V41 Elden Ring ER23",v,library},
                new String[]{directory,label,"ER22",library},
                new String[]{directory,label,v,"other.so"},
                new String[]{"../driver",label,v,library},
                new String[]{directory,"",v,library})) {
            try { EldenDriver.bundledDirectory(invalid[0],invalid[1],invalid[2],invalid[3]);
                  throw new AssertionError(Arrays.toString(invalid)); }
            catch (IOException expected) {}
        }
        File dir=Files.createTempDirectory("er-driver").toFile();
        File lib=new File(dir,"libvulkan_freedreno.so");
        byte[] h={127,'E','L','F',2,1,1,0,0,0,0,0,0,0,0,0,3,0,(byte)183,0};
        Files.write(lib.toPath(),Arrays.copyOf(h,64));
        EldenDriver.validate(dir,lib.getName());
        for(String n:new String[]{"../lib.so","/lib.so","missing.so","lib.so\nBAD=1","meta.json"}) reject(dir,n);
        h[18]=62;Files.write(lib.toPath(),Arrays.copyOf(h,64));reject(dir,lib.getName());
        Files.delete(lib.toPath());Files.delete(dir.toPath());
        for(String path:args) {
            File pkg=new File(path);
            EldenDriver.validate(pkg.getParentFile(),pkg.getName());
        }
        System.out.println("PASS grass patch operands and ARM64 driver validation");
    }
}
