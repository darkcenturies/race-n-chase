"""Capture real collision contacts without changing engine object/save layouts."""
import re

def once(source,old,new):
    if source.count(old)!=1:raise ValueError('Vehicle dent boundary differs: '+old)
    return source.replace(old,new,1)

def patch_vehicle_deform(name,source):
    if name=='Physical.cpp':
        source='#include "VehicleDeform.h"\n'+source
        pattern=r'([AB])->SetDamagedPieceRecord\(aColPoints\[i\]\.piece[AB], (impulse[AB]), ([AB]), aColPoints\[i\]\.normal\);'
        def contact(match):
            return '(Gta2kVehicleDeformContact('+match[1]+',aColPoints[i].point,aColPoints[i].normal,'+match[2]+','+match[3]+'), '+match[0][:-1]+');'
        source,count=re.subn(pattern,contact,source)
        if count!=18:raise ValueError(f'Expected 18 native collision records, got {count}')
    elif name=='Automobile.cpp':
        source='#include "VehicleDeform.h"\n#include "VehicleCollisionDamage.h"\n'+source
        source=once(source,'CAutomobile::Fix(void)\n{','CAutomobile::Fix(void)\n{\n    Gta2kVehicleDeformReset(this);')
        source=once(source,'CAutomobile::PreRender(void)\n{','CAutomobile::PreRender(void)\n{\n    Gta2kVehicleDeformApply(*this);')
        source=once(source,'''impulse * pHandling->fCollisionDamageMultiplier > 900.0f ||
\t\t\t\tm_pDamageEntity && m_pDamageEntity->IsVehicle() && (((CVehicle*)m_pDamageEntity)->m_fDamageImpulse + impulse) * pHandling->fCollisionDamageMultiplier > 1000.0f''',
            '''gta2k::CollisionDetachesWheel(impulse,pHandling->fCollisionDamageMultiplier,
                    m_pDamageEntity && m_pDamageEntity->IsVehicle(),
                    m_pDamageEntity && m_pDamageEntity->IsVehicle()?((CVehicle*)m_pDamageEntity)->m_fDamageImpulse:0)''')
        source=once(source,'''case CAR_PIECE_WING_RF:
\t\t\t\t\t\tSetWheelMissing(CARWHEEL_FRONT_LEFT);''', '''case CAR_PIECE_WING_RF:
\t\t\t\t\t\tSetWheelMissing(CARWHEEL_FRONT_RIGHT);''')
    elif name=='Entity.cpp':
        source='#include "VehicleDeform.h"\n'+source
        source=once(source,'CEntity::DeleteRwObject(void)\n{',
            'CEntity::DeleteRwObject(void)\n{\n    Gta2kVehicleDeformReset(this);')
    elif name=='re3.cpp':
        source='#include "VehicleDeform.h"\n'+source
        source=once(source,'DebugMenuPopulate(void)\n{',
            'DebugMenuPopulate(void)\n{\n    DebugMenuAddVarBool8("GTA 2000 / Experimental","Localized vehicle dents",&Gta2kVehicleDeformation,Gta2kVehicleDeformChanged);')
    return source
