"""Inspect the two CubeGame review meshes in UE Python without saving any assets."""
import unreal


ROOT = "/Game/ElfRangerMannequin/"


def load(name, expected_type):
    asset = unreal.load_asset(ROOT + name)
    if not isinstance(asset, expected_type):
        raise RuntimeError(f"Missing or unexpected asset type for {ROOT}{name}")
    return asset


def hierarchy(mesh):
    component = unreal.new_object(unreal.SkeletalMeshComponent)
    component.set_skeletal_mesh_asset(mesh)
    bones = {}
    for index in range(component.get_num_bones()):
        bone = component.get_bone_name(index)
        bones[str(bone)] = str(component.get_parent_bone(bone))
    return bones


def inspect_targets():
    skeleton = load("SKEL_ElfRangerMannequin", unreal.Skeleton)
    unreal.log(f"ANIM01 skeleton={skeleton.get_path_name()}")
    reference = None
    for name in ("мужской_манекен", "женский_манекен"):
        mesh = load(name, unreal.SkeletalMesh)
        if mesh.get_editor_property("skeleton") != skeleton:
            raise RuntimeError(f"Unexpected skeleton on {name}")
        bones = hierarchy(mesh)
        if not bones or (reference is not None and bones != reference):
            raise RuntimeError(f"Missing or mismatched bone hierarchy on {name}")
        unreal.log(f"ANIM01 mesh={name} bones={len(bones)}")
        reference = bones

    for side in ("L", "R"):
        for chain in (("Pelvis", f"Thigh_{side}", f"Calf_{side}", f"Foot_{side}", f"Toe_{side}"),
                      ("Chest", f"Clavicle_{side}", f"UpperArm_{side}", f"Forearm_{side}",
                       f"Hand_{side}", f"Grip_{side}")):
            for parent, child in zip(chain, chain[1:]):
                if reference.get(child) != parent:
                    raise RuntimeError(f"Expected {parent} as parent of {child}")
    for bone, parent in reference.items():
        unreal.log(f"ANIM01 bone={bone} parent={parent}")
    for motion in ("Idle", "Walk", "Run"):
        clip = load("Locomotion/Mannequin_" + motion, unreal.AnimSequence)
        if clip.get_editor_property("skeleton") != skeleton or clip.get_play_length() <= 0:
            raise RuntimeError(f"Invalid reference sequence {motion}")
        unreal.log(f"ANIM01 reference={motion} duration={clip.get_play_length():.4f}")
    for side in ("L", "R"):
        grip = load("Rig/POSE_ElfRangerMannequin_Grip_" + side, unreal.ControlRigPoseAsset)
        unreal.log(f"ANIM01 grip={side} type={grip.get_class().get_name()}")
    load("Rig/CR_ElfRangerMannequin", unreal.ControlRigBlueprint)
    for folder, name in (("Materials", "BaseBody"), ("Materials", "Ears"),
                         ("Materials", "Head"), ("Textures", "ElfRanger_Visual_Color")):
        path = f"/Game/ElfRangerVisual/ElfRanger_Visual/{folder}/{name}"
        if not unreal.load_asset(path):
            raise RuntimeError(f"Missing mannequin dependency {path}")
    unreal.log("ANIM01 target check passed")


if __name__ == "__main__":
    inspect_targets()
