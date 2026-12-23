"""Remove variant-only behavior from the regular cars occupying gang script slots."""
import re

MODEL_IDS = {132:104, 134:95, 135:109, 136:92, 137:101, 138:112, 139:130}
MODEL_ENUMS = {'MI_BELLYUP':'MI_MULE', 'MI_MAFIA':'MI_SENTINEL',
    'MI_YARDIE':'MI_ESPERANT', 'MI_YAKUZA':'MI_STINGER',
    'MI_DIABLOS':'MI_INFERNUS', 'MI_COLUMB':'MI_BOBCAT', 'MI_HOODS':'MI_RUMPO'}


def once(source, old, new):
    if source.count(old)!=1:raise ValueError('Regular gang vehicle patch source drift: '+old[:80])
    return source.replace(old,new)


def patch_regular_gang_vehicles(name, source):
    if name=='Automobile.cpp':
        source=once(source, '\tcase MI_YARDIE:\n\t// beta also had esperanto here it seems\n\t\tHydraulicControl();\n\t\tbreak;\n', '')
        source=once(source, 'GetModelIndex() != MI_YARDIE && !CVehicle::bCheat3', '!CVehicle::bCheat3')
    elif name=='Cam.cpp':
        old='\tbool correctAlpha = true;\n\t//\tif (SA checks if we aren\'t in work car, why?) {\n\tif (!isCar || car->GetModelIndex() != MI_YARDIE) {\n\t\tcorrectAlpha = false;\n\t}\n\telse {\n\t\txMovement = 0.0f;\n\t\tyMovement = 0.0f;\n\t}'
        source=once(source,old,'\tbool correctAlpha = false; // Regular Esperanto has no lowrider camera lock.')
    elif name=='PedAI.cpp':
        source=once(source, '\t\t\t\tif (veh->GetModelIndex() == MI_YARDIE)\n\t\t\t\t\taddDoorSmoke = true;\n','')
    elif name=='AudioLogic.cpp':
        match=re.search(r'(aVehicleSettings\[MAX_CARS\] = \{\n)(.*?)(\n\};)',source,re.S)
        if not match:raise ValueError('Missing native vehicle sound table')
        rows=match[2].splitlines()
        # Native table begins at model 90; preserve all other rows and bank choices.
        if len(rows)<61 or any(not rows[i-90].lstrip().startswith('{') for i in MODEL_IDS):
            raise ValueError('Native vehicle sound table layout changed')
        new=rows.copy()
        for alias,donor in MODEL_IDS.items():new[alias-90]=rows[donor-90]
        source=source[:match.start(2)]+'\n'.join(new)+source[match.end(2):]
    elif name=='PolRadio.cpp':
        old='switch (veh->GetModelIndex()) {'
        mapping='([&]() { switch (veh->GetModelIndex()) { '
        mapping+=''.join('case '+a+': return int('+d+'); ' for a,d in MODEL_ENUMS.items())
        mapping+='default: return int(veh->GetModelIndex()); } })()'
        # An expression preserves the upstream EX_VEHICLE_LOADER if/else structure.
        source=once(source,old,'switch ('+mapping+') {')
    return source


def patch(files):
    from pathlib import PurePosixPath
    for path,data in tuple(files.items()):
        if PurePosixPath(path).name in {'Automobile.cpp','Cam.cpp','PedAI.cpp','AudioLogic.cpp','PolRadio.cpp'}:
            files[path]=patch_regular_gang_vehicles(PurePosixPath(path).name,data.decode('latin1')).encode('latin1')
