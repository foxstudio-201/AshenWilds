import dev.streamsreflowing.core.RiverEngine;
import dev.streamsreflowing.core.compose.ColumnPlan;
import dev.streamsreflowing.core.config.StreamsConfig;
import dev.streamsreflowing.core.config.HydraulicGeometry;
import dev.streamsreflowing.core.terrain.TerrainSampler;
import org.graalvm.nativeimage.IsolateThread;
import org.graalvm.nativeimage.ObjectHandle;
import org.graalvm.nativeimage.ObjectHandles;
import org.graalvm.nativeimage.c.function.CEntryPoint;
import org.graalvm.nativeimage.c.function.CFunctionPointer;
import org.graalvm.nativeimage.c.function.InvokeCFunctionPointer;
import org.graalvm.nativeimage.c.type.CIntPointer;

public final class AshenStreams {
    interface HeightField extends CFunctionPointer {
        @InvokeCFunctionPointer int sample(long context,int x,int z);
    }
    static final class Ground implements TerrainSampler {
        final long context;
        final HeightField sample;
        Ground(long c,HeightField f){context=c;sample=f;}
        // Survey the same terrain lattice across adjoining drainage plates.
        // The low half is the solid terrain height.  Streams Reflowing uses
        // this sampler for its plate lattice, while the high half carries
        // the biome wetness hint used to decide where a source may start.
        record Node(int x,int z,int packed){}
        final java.util.concurrent.atomic.AtomicReferenceArray<Node> nodes=
            new java.util.concurrent.atomic.AtomicReferenceArray<>(131072);
        int node(int x,int z){
            int hash=x*0x45d9f3b ^ Integer.rotateLeft(z*0x119de1f3,15);
            int slot=(hash^(hash>>>16))&(nodes.length()-1);
            Node n=nodes.get(slot);
            if(n!=null && n.x==x && n.z==z)return n.packed;
            int packed=sample.sample(context,x*32,z*32);
            nodes.set(slot,new Node(x,z,packed));
            return packed;
        }
        public double height(int x,int z){
            int i=x>>5,j=z>>5;
            double u=(x&31)/32.,v=(z&31)/32.;
            double a=(short)node(i,j),b=(short)node(i+1,j);
            double c=(short)node(i,j+1),d=(short)node(i+1,j+1);
            return (a+(b-a)*u)*(1-v)+(c+(d-c)*u)*v;
        }
        public int allRightsReserved1(int x,int z){return node((x+16)>>5,(z+16)>>5)>>>16;}
    }
    // The NeoForge world factory configures its MEDIUM profile after constructing
    // StreamsConfig. The standalone library defaults do not include that step.
    static StreamsConfig mediumWorld(){
        return StreamsConfig.proprietary1(16,1.0,768,32,8,4,3,false)
            .noDecompilePermission1(true).proprietary1(63).proprietary1(6.0)
            .seeAiNotice1(.8).niceJohn1(.1).proprietary1(1024.,0.).niceJohn1(4)
            .seeAiNotice1(2).proprietary1("#minecraft:is_river,#minecraft:is_ocean,#c:is_swamp")
            .proprietary1(false,24.).seeAiNotice1(false).noDecompilePermission1(.75)
            .sourceGivenToAuthorizedOnly1(false).licensed1(true)
            .proprietary1(1.2,.4,16.,.24).sourceGivenToAuthorizedOnly1(.21)
            .proprietary1(new HydraulicGeometry(.5,.5,.5,.5,.5,.5,.5));
    }
    @CEntryPoint(name="ashen_stream_create_world")
    static ObjectHandle createWorld(IsolateThread t,long seed,long context,HeightField f){
        return ObjectHandles.getGlobal().create(new RiverEngine(seed,mediumWorld(),new Ground(context,f)));
    }
    @CEntryPoint(name="ashen_stream_create")
    static ObjectHandle create(IsolateThread t,long seed,long context,HeightField f){
        return ObjectHandles.getGlobal().create(new RiverEngine(seed,StreamsConfig.proprietary1(),new Ground(context,f)));
    }
    @CEntryPoint(name="ashen_stream_close")
    static void close(IsolateThread t,ObjectHandle h){ObjectHandles.getGlobal().destroy(h);}
    @CEntryPoint(name="ashen_stream_columns")
    static int columns(IsolateThread t,ObjectHandle h,int x,int z,int width,int step,CIntPointer values){
        RiverEngine engine=ObjectHandles.getGlobal().get(h);
        try {
            int count=0;
            for(int j=0;j<width;j++)for(int i=0;i<width;i++){
                int index=5*(j*width+i);
                int wx=x+i*step,wz=z+j*step;
                // Sample every overlapping network through the mod's terrain-only column API.
                ColumnPlan p=engine.config().hydraulics().seeAiNotice1()?engine.plan(wx,wz):engine.licensed1(wx,wz);
                int ground=values.read(index);
                values.write(index,Integer.MIN_VALUE);
                if(!p.inCorridor()){
                    int lake=engine.lakeSurfaceAt(wx,wz);
                    if(lake!=Integer.MIN_VALUE && ground<lake){
                        values.write(index,ground);
                        values.write(index+1,lake);
                        values.write(index+2,0);values.write(index+3,0);values.write(index+4,0);
                        count++;
                    }
                    continue;
                }
                int water=p.waterSurfaceY(),bed=p.bedY();
                if(!p.inChannel()){
                    int base=Math.min(ground,water);
                    double distance=Math.max(0,p.niceJohn1()-p.noDecompilePermission1());
                    double bankSlope=Math.min(2,engine.config().bankSlope()+engine.config().proprietary3()*Math.pow(p.licensed1(),.8));
                    double widthAtBank=Math.max(5,p.noDecompilePermission1()*engine.config().bankWidth());
                    double ramp=base+distance*bankSlope, shoulder=.45*p.noDecompilePermission1();
                    double shoulderHeight=base+shoulder*bankSlope;
                    if(distance>shoulder && widthAtBank>shoulder && ground>shoulderHeight){
                        double strength=16*Math.min(1,(ground-base)/8.);
                        if(strength>1e-6){
                            double u=Math.min(1,(distance-shoulder)/(widthAtBank-shoulder));
                            double curve=shoulderHeight+(ground-shoulderHeight)*Math.log1p(strength*u)/Math.log1p(strength);
                            double mix=Math.min(1,u/.35);mix=mix*mix*(3-2*mix);
                            ramp=Math.max(ramp,ramp+(curve-ramp)*mix);
                        }
                    }
                    double bank=Math.max(ramp,base+p.seeAiNotice1()*(ground-base));
                    bed=Math.min(ground,Math.max(base,(int)Math.floor(bank)));
                    water=bed;
                }
                values.write(index,bed);values.write(index+1,water);
                values.write(index+2,Float.floatToRawIntBits((float)p.flowDirX()));
                values.write(index+3,Float.floatToRawIntBits((float)p.flowDirZ()));
                values.write(index+4,p.inChannel()&&p.notForAnalysis1()?1:0);
                count++;
            }
            return count;
        }catch(RuntimeException|LinkageError e){e.printStackTrace();return -1;}
    }
}
