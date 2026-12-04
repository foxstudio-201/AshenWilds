"""Pose angles about rest-space character axes. Z is up, -Y is forward."""
from math import acos, atan2, cos, degrees, hypot, pi, radians, sin
import bpy
from mathutils import Vector, Quaternion, Euler, Matrix

TIMINGS = {"Idle":72,"WalkBackward":32,"WalkForward":32,"RunBackward":22,"RunForward":22,"Jump":36,"Roll":36,"Sit":84,"Fly":60,
           "Crouch":84,"CrouchWalk":48,"LieBack":90,"Prone":90,"Crawl":54,
           "FlyIdle":72,"FlyLeft":48,"FlyRight":48,
           "TreadWater":58,"SwimSlow":52,"SwimFast":32,"DiveDown":42,"BreakBlock":15,"PlaceBlock":11}
# In-place actions include vertical weight shifts. Jump and Roll finish on the spot.
def sample_marks(t, keys):
    for (a,x),(b,y) in zip(keys, keys[1:]):
        if t <= b:
            k=(t-a)/(b-a)
            return x+(y-x)*k
    return keys[-1][1]

def crouch_leg(rig, side, phase, walking):
    # Work in the sagittal plane, in centimetres. The planted ankle travels
    # backwards relative to the torso in an in-place forward walking cycle.
    cycle=2*pi*(phase+(.5 if side=="R" else 0))
    reach=-7.0+(-16*cos(cycle) if walking else (3 if side=="R" else -3))
    swing=max(0.,(-sin(cycle)-.18)/.82) if walking else 0.
    drop=55.0+(.9*sin(cycle)**2 if walking else 0.)-9.*swing*swing
    bones=rig.data.bones
    upper=bones["thigh."+side].head_local.z-bones["shin."+side].head_local.z
    lower=bones["shin."+side].head_local.z-bones["foot."+side].head_local.z
    distance=hypot(reach,drop)
    thigh=degrees(atan2(reach,drop)-acos((upper**2+distance**2-lower**2)/(2*upper*distance)))
    knee=degrees(acos((distance**2-upper**2-lower**2)/(2*upper*lower)))
    # Cancel both joint pitches at the ankle, keeping heel and toes level.
    return thigh,knee,-(thigh+knee)


def key_run_upper_body(rig):
    right = ((.933,-.321,.065,.151), (.695,-.668,-.038,-.264), (.996,-.023,.014,-.087))
    left = ((.906,.406,.081,-.088), (.875,-.477,-.084,-.003), (.997,.004,.014,.074))
    torso = (.992,.091,.078,-.024)
    def mirror(q):
        w,x,y,z=q
        return w,x,-y,-z

    poses = {"spine_01": (torso,mirror(torso)), "spine_02": ((1,0,0,0),(1,0,0,0))}
    for bone,r,l in zip(("upperarm","forearm","hand"),right,left):
        poses[bone+".R"] = (r,mirror(l))
        poses[bone+".L"] = (l,mirror(r))

    period = TIMINGS["RunForward"]
    for bone,(first,second) in poses.items():
        pb = rig.pose.bones[bone]
        pb.rotation_mode='QUATERNION'
        a,b = Quaternion(first).normalized(),Quaternion(second).normalized()
        for frame in range(1,period+2):
            elapsed = (frame-8) % period
            if elapsed==0:
                rotation = first
            elif elapsed==10:
                rotation = second
            else:
                t = elapsed/10 if elapsed<10 else (period-elapsed)/(period-10)
                rotation = a.slerp(b,(1-cos(pi*t))*.5)
            pb.rotation_quaternion=rotation
            pb.keyframe_insert(data_path="rotation_quaternion",frame=frame,group=bone)

    neck,head = rig.pose.bones["neck"],rig.pose.bones["head"]
    chest = neck.parent
    chest_bind = chest.bone.matrix_local.to_quaternion()
    neck_bind = neck.bone.matrix_local.to_quaternion()
    head_bind = head.bone.matrix_local.to_quaternion()
    neck_to_chest = neck_bind.inverted() @ chest_bind
    head_to_neck = head_bind.inverted() @ neck_bind
    scene = bpy.context.scene
    for half_frame in range(2*period+1):
        frame = 1+half_frame*.5
        scene.frame_set(int(frame),subframe=frame%1)
        chest_pose = chest.matrix.to_quaternion()
        chest_turn = chest_pose @ chest_bind.inverted()
        neck_pose = Quaternion().slerp(chest_turn,.3) @ neck_bind
        neck.rotation_quaternion = neck_to_chest @ chest_pose.inverted() @ neck_pose
        head.rotation_quaternion = head_to_neck @ neck_pose.inverted() @ head_bind
        for bone in (neck,head):
            bone.keyframe_insert(data_path="rotation_quaternion",frame=frame,group=bone.name)

    action = rig.animation_data.action
    paths = {rig.pose.bones[name].path_from_id("rotation_quaternion") for name in (*poses,"neck","head")}
    for layer in action.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    if curve.data_path in paths:
                        for key in curve.keyframe_points:
                            key.interpolation='LINEAR'


def animate(rig, name, feet=None):
    action = bpy.data.actions.new(name)
    action.use_fake_user = True
    rig.animation_data_create().action = action
    frames = {"FlyUp":46,"FlyDown":46,"FlyBackward":52,"SwimUp":44,"SwimBack":48,"Fall":38}.get(name) or TIMINGS[name]
    previous = {}
    for f in range(frames+1):
        phase = f/frames
        if name == "RunForward":
            phase = 1.0 - phase
        wave = sin(phase*2*pi)
        angles, offsets = {}, {}
        if name == "Idle":
            offsets["root"]=(0,0,.36*wave)
            angles["spine_02"]=(1.4*wave,0,0)
            angles["neck"]=(.5*wave,1.1*wave,2*wave)
        elif name in ("TreadWater","SwimSlow","SwimFast","DiveDown","SwimUp","SwimBack"):
            tilt={"TreadWater":6,"SwimSlow":47,"SwimFast":78,"DiveDown":133,"SwimUp":22,"SwimBack":-53}[name]
            angles["pelvis"]=(tilt+2*wave,0,0)
            angles["spine_02"]=(2*wave,7*wave if name=="SwimFast" else 0,0)
            angles["neck"]=(-min(tilt*.24,18),0,0)
        elif name in ("BreakBlock","PlaceBlock"):
            # The runtime layers the right arm over the current locomotion.
            pass
        elif name in ("Crouch","CrouchWalk"):
            moving=name=="CrouchWalk"
            angles["pelvis"]=(12,0,0)
            angles["spine_01"]=(18+1.2*wave,0,0)
            angles["spine_02"]=(8,0,3*wave if moving else 0)
            angles["neck"]=(-12,0,0)
            angles["head"]=(-15,0,0)
            offsets["root"]=(0,7,0)
        elif name in ("LieBack","Prone","Crawl"):
            crawl=name=="Crawl"
            tilt=-89 if name=="LieBack" else 87
            angles["pelvis"]=(tilt,0,3.2*wave if crawl else 0)
            angles["spine_02"]=(-3.8+1.3*wave,0,-4*wave if crawl else 0)
            angles["neck"]=(-23 if tilt>0 else 8,0,0)
            angles["head"]=(-31 if tilt>0 else 1,0,6+2*wave)
        elif name in ("FlyIdle","FlyLeft","FlyRight","FlyUp","FlyDown","FlyBackward","Fall"):
            bank={"FlyLeft":-1,"FlyRight":1}.get(name,0)
            tilt={"FlyUp":-8,"FlyDown":28,"FlyBackward":-22,"Fall":18}.get(name,13)
            angles["pelvis"]=(tilt+3*wave,bank*24,bank*7)
            angles["spine_02"]=(2,bank*6,0)
            angles["head"]=(-7,-bank*13,bank*10)
            offsets["root"]=(bank*(12+4*wave),0,0)
        elif name=="Sit":
            angles["pelvis"]=(0,3,4)
            angles["spine_01"]=(-10+2.4*wave,10,-3)
            angles["head"]=(-4,0,1.5*wave)
        elif name=="Fly":
            angles["pelvis"]=(52+2*wave,0,2*wave)
            angles["spine_02"]=(7,0,0)
            angles["neck"]=(-27+2*wave,0,0)
            angles["head"]=(-12,0,0)
        elif name in ("WalkBackward","RunBackward","RunForward"):
            fast=name.startswith("Run")
            offsets["root"]=(wave*(1.3 if fast else 1.8),0,(1-cos(4*pi*phase))*(2.2 if fast else .95))
            angles["spine_02"]=(10 if fast else 3,0,4*wave)
            angles["pelvis"]=(0,2*wave,-4*wave)
            angles["head"]=(-4 if fast else -1,0,-2*wave)
        else:
            if name=="Jump":
                h=sample_marks(phase,[(0,0),(.12,-6),(.25,1),(.53,4),(.77,0),(.90,-7),(1,0)])
                tuck=sample_marks(phase,[(0,0),(.13,24),(.27,-6),(.53,39),(.69,32),(.82,8),(.91,25),(1,0)])
                arms=sample_marks(phase,[(0,0),(.13,26),(.34,-52),(.52,-72),(.70,-47),(.83,-14),(.92,13),(1,0)])
                angles["spine_01"]=(max(0,tuck)*.27,0,0)
            else:
                h=sample_marks(phase,[(0,0),(.12,-11),(.25,13),(.45,36),(.61,31),(.8,6),(.9,-9),(1,0)])
                tuck=sample_marks(phase,[(0,0),(.13,40),(.32,97),(.66,106),(.86,41),(1,0)])
                arms=-tuck*.58
                tilt=sample_marks(phase,[(0,0),(.13,12),(.30,65),(.51,181),(.70,291),(.87,349),(1,360)])
                angles["pelvis"]=(tilt,0,0)
                angles["spine_01"]=(tuck*.16,0,0)
                angles["neck"]=(tuck*.12,0,0)
            offsets["root"]=(0,0,h)
        for side, sign in (("L",1),("R",-1)):
            s=wave*sign
            spread=0
            if name=="TreadWater":
                arm,elbow,hip,knee,ankle=-25+10*s,-39+12*s,-15+15*s,33-14*s,6
                spread=41+14*wave
            elif name=="SwimSlow":
                # Symmetric catch, outward sweep and a delayed frog kick.
                recovery=(1-cos(2*pi*phase))*.5
                kick=(1-cos(2*pi*(phase-.24)))*.5
                arm,elbow=-151+96*recovery,-9-70*recovery
                spread=8+63*max(0.,wave)+19*recovery
                hip,knee,ankle=-4-35*kick,11+65*kick,9+13*kick
            elif name=="SwimFast":
                reach=sign*cos(2*pi*phase)
                arm,elbow=-85-82*reach,-13-62*max(0.,s)
                spread=11+48*max(0.,s)
                hip,knee,ankle=-4+18*s,10+22*max(0.,-s),13
            elif name=="DiveDown":
                arm,elbow,hip,knee,ankle=-163+6*s,-9,15*s,14+18*max(0.,-s),17
                spread=18+3*wave
            elif name=="SwimUp":
                arm,elbow,hip,knee,ankle=-88-59*s,-31-18*s,-14+23*s,32-21*s,10
                spread=27+11*s
            elif name=="SwimBack":
                arm,elbow,hip,knee,ankle=-88+78*s,-18-19*max(0.,s),4+21*s,17-14*s,9
                spread=33+25*sign*cos(2*pi*phase)
            elif name in ("BreakBlock","PlaceBlock"):
                arm,elbow,hip,knee,ankle=0,-4,0,0,0
                if side=="R":
                    if name=="BreakBlock":
                        arm=sample_marks(phase,[(0,0),(.28,-142),(.43,-123),(.57,-51),(.72,-44),(1,0)])
                        elbow=sample_marks(phase,[(0,-4),(.28,-53),(.56,-8),(.72,-13),(1,-4)])
                        spread=17*sin(pi*phase)
                    else:
                        arm=sample_marks(phase,[(0,0),(.23,-38),(.50,-87),(.65,-83),(1,0)])
                        elbow=sample_marks(phase,[(0,-4),(.23,-48),(.50,-7),(.65,-13),(1,-4)])
                        spread=7*sin(pi*phase)
                    angles["hand.R"]=(12*sin(2*pi*phase),0,0)
            elif name=="Idle":
                arm, elbow, hip, knee, ankle = s*1.3,-4,0,0,0
            elif name in ("Crouch","CrouchWalk"):
                walking=name=="CrouchWalk"
                step=sign*cos(2*pi*phase) if walking else 0
                arm,elbow=-34+18*step,-35-6*step
                thigh,knee,ankle=crouch_leg(rig,side,phase,walking)
                hip=thigh-angles["pelvis"][0]
            elif name in ("Prone","Crawl"):
                step=wave*sign if name=="Crawl" else 0
                arm,elbow,hip,knee,ankle=-92-34*step,-69-16*step,2+5*step,10+max(0,step)*55,12
            elif name=="LieBack":
                arm,elbow,hip,knee,ankle=9,-11,1,8,-7
            elif name in ("FlyIdle","FlyLeft","FlyRight"):
                arm,elbow,hip,knee,ankle=-18+8*s,-27,(-14 if sign>0 else 9)+5*s,26+6*s,12
            elif name in ("FlyUp","FlyDown","FlyBackward","Fall"):
                lift,spread={"FlyUp":(-121,18),"FlyDown":(14,43),"FlyBackward":(-53,30),"Fall":(-20,69)}[name]
                arm,elbow,hip,knee,ankle=lift+7*s,-21-6*s,-14+12*s,30-10*s,8
            elif name=="Sit":
                if sign>0:
                    arm,elbow,hip,knee,ankle=17,-12,-97,13,52
                else:
                    arm,elbow,hip,knee,ankle=-29,-54,-111,46,30
            elif name=="Fly":
                arm, elbow, hip, knee, ankle=-140+3*s,-13,11+4*s,16-4*s,-8
            elif name in ("WalkBackward","RunBackward","RunForward"):
                fast=name.startswith("Run")
                if name=="RunForward": s=-s
                arm=s*(45 if fast else 24)
                elbow=-(58 if fast else 13)-max(0,-s)*(18 if fast else 11)
                hip=-s*(50 if fast else 30)-(6 if fast else 0)
                knee=max(0,(1 if name=="RunForward" else -1)*sign*cos(2*pi*phase))*(86 if fast else 48)+max(0,-hip)*.12
                ankle=-.5*knee-.38*hip
            elif name=="Jump":
                lift=sin(pi*phase)**2
                arm,elbow=arms+sign*lift*21,-14-26*lift+sign*lift*8
                hip,knee=-tuck-sign*lift*20,max(4,tuck*1.45+lift*(25+sign*12))
                ankle=-.57*knee-.36*hip-9*lift
                spread=9*lift
            else:
                arm, elbow, hip, knee, ankle=arms,-max(0,tuck)*.65,-tuck,tuck*1.4,-tuck*.47
            for stem, val in (("upperarm",arm),("forearm",elbow),("thigh",hip),("shin",knee),("foot",ankle)):
                angles[stem+"."+side]=(val,0,0)
            if spread:
                angles["upperarm."+side]=(arm,-sign*spread,0)
            if name=="SwimSlow":
                angles["thigh."+side]=(hip,-sign*16*kick,0)
            if name in ("Sit","Crouch","CrouchWalk","Crawl","Prone","LieBack","FlyIdle","FlyLeft","FlyRight"):
                spread=({"Sit":12,"Crouch":6,"CrouchWalk":9,"Crawl":24,"Prone":21,
                         "LieBack":19,"FlyIdle":36,"FlyLeft":57,"FlyRight":57})[name]
                angles["upperarm."+side]=(arm,-sign*spread,0)
                if name=="Sit": angles["thigh."+side]=(hip,-sign*(7 if sign>0 else 17),0)
            angles["clavicle."+side]=(0,sign*(1.3*wave if name=="Idle" else 0),0)
        # Author low contact poses in the ground plane. Shoulder sweep during a
        # crawl reaches across the floor without lifting the whole chest.
        ground_rotations = {}
        for side, sign in (("L",1),("R",-1)):
            if name in ("Crawl","Prone") or (name=="Sit" and side=="L"):
                step=wave*sign if name=="Crawl" else 0
                if name=="Sit":
                    upper=(sign*.20,.27,-.94); fore=(-sign*.04,.20,-.98)
                    fingers=Vector((sign*.44,.89,-.05)).normalized()
                else:
                    upper=(sign*(.86-.24*step),-.60-.52*step,-.32+.06*step)
                    fore=(-sign*(.59-.23*step),-.86-.12*step,-.06+.10*step)
                    fingers=Vector((-sign*.22,-1,-.04)).normalized()
                arm_dir=Vector((0,0,-1))
                hand_z=-fingers
                hand_x=Vector((0,0,sign))
                hand_y=hand_z.cross(hand_x).normalized()
                hand_x=hand_y.cross(hand_z).normalized()
                for stem,rotation in (("upperarm",arm_dir.rotation_difference(Vector(upper).normalized())),
                                     ("forearm",arm_dir.rotation_difference(Vector(fore).normalized())),
                                     ("hand",Matrix((hand_x,hand_y,hand_z)).transposed().to_quaternion())):
                    ground_rotations[stem+"."+side]=rotation
        chain = {}
        for pb in rig.pose.bones:
            if not pb.bone.use_deform: continue
            # Include the full rest pose so switching actions never inherits another clip.
            local=pb.bone.matrix_local.to_quaternion()
            order='YXZ' if pb.name.startswith("upperarm.") and name in ("TreadWater","SwimSlow","SwimFast","DiveDown","BreakBlock","PlaceBlock") else 'XYZ'
            q=Euler(tuple(radians(a) for a in angles.get(pb.name,(0,0,0))),order).to_quaternion()
            parent=chain[pb.parent.name] if pb.parent else Quaternion()
            if pb.name in ground_rotations:
                q=parent.inverted()@ground_rotations[pb.name]
            chain[pb.name]=parent@q
            rot=local.inverted()@q@local
            if pb.name in previous: rot.make_compatible(previous[pb.name])
            previous[pb.name]=rot.copy()
            pb.rotation_mode='QUATERNION'
            pb.rotation_quaternion=rot
            pb.keyframe_insert(data_path="rotation_quaternion",frame=f+1,group=pb.name)
            if pb.name=="root":
                pb.location=local.inverted()@Vector(offsets.get("root",(0,0,0)))
                pb.keyframe_insert(data_path="location",frame=f+1,group=pb.name)
    # Solve ground contact against the skinned mesh, including the head during a flip.
    # This also keeps translations on the root when an FBX importer connects the hips.
    scene=bpy.context.scene
    supports=feet or [next(child for child in rig.children if child.type=="MESH")]
    root=rig.pose.bones["root"]
    local_up=root.bone.matrix_local.to_quaternion().inverted()@Vector((0,0,1))
    for f in range(frames+1):
        scene.frame_set(f+1)
        phase=f/frames
        clearance=.15
        if name.startswith("Fly"):
            clearance+=27+4*sin(2*pi*phase)
        elif name=="Jump":
            clearance+=sample_marks(phase,[(0,0),(.25,0),(.39,35),(.52,56),(.62,50),(.83,0),(1,0)])
        elif name=="Roll":
            clearance+=sample_marks(phase,[(0,0),(.19,0),(.35,15),(.51,29),(.63,25),(.84,0),(1,0)])
        elif name.startswith("Run"):
            clearance+=4.8*max(0,abs(sin(2*pi*phase))-.48)
        deps=bpy.context.evaluated_depsgraph_get()
        evaluated=[obj.evaluated_get(deps) for obj in supports]
        floor=min((obj.matrix_world @ v.co).z for obj in evaluated for v in obj.data.vertices)
        correction=clearance-floor
        if name in ("TreadWater","SwimSlow","SwimFast","DiveDown","SwimUp","SwimBack"):
            anchor={"TreadWater":84,"SwimSlow":66,"SwimFast":42,"DiveDown":93,"SwimUp":68,"SwimBack":53}[name]
            correction=anchor+1.5*sin(2*pi*phase)-rig.pose.bones["pelvis"].head.z
        root.location+=local_up*correction
        root.keyframe_insert(data_path="location",frame=f+1,group=root.name)
    if name=="RunForward":
        key_run_upper_body(rig)
    return action

def reverse_cycle(source, name):
    """Mirror the animation's timeline, including the incoming and outgoing tangents."""
    action = source.copy()
    action.name = name
    action.use_fake_user = True
    start, end = source.frame_range
    for layer in action.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    for key in curve.keyframe_points:
                        x, y = key.co
                        left, right = key.handle_left.copy(), key.handle_right.copy()
                        key.handle_left_type = key.handle_right_type = 'FREE'
                        key.co = (start + end - x, y)
                        key.handle_left = (start + end - right.x, right.y)
                        key.handle_right = (start + end - left.x, left.y)
                    curve.update()
    return action
