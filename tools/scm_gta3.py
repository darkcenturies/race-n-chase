"""Bounded local GTA III SCM reader using the pinned native interpreter schema.

Only authored coordinate changes are distributed, never the owner's script.
GTA III floats are signed 16-bit fixed-point values, unlike later SCM formats.
"""
import re,struct
from pathlib import Path

def schema(source):
    return schema_text((source/'ScriptCommands.h').read_text(),(source/'ScriptDebug.cpp').read_text())

def schema_text(header,debug):
    names=re.findall(r'\bCOMMAND_([A-Z0-9_]+)',header)
    result={}
    for name,inp,out in re.findall(r'REGISTER_COMMAND\(COMMAND_(\w+), INPUT_ARGUMENTS\((.*?)\), OUTPUT_ARGUMENTS\((.*?)\)',debug):
        if name in names:result[names.index(name)]=(name,re.findall(r'ARGTYPE_\w+',inp+out))
    # The native debug listing does not describe the variable argument tail.
    result[names.index('START_NEW_SCRIPT')]=('START_NEW_SCRIPT',['ARGTYPE_LABEL','ARGUMENTS'])
    result[names.index('CREATE_PLAYER')][1].append('ARGTYPE_INT')
    for name in ('ABS_VAR_INT','ABS_LVAR_INT','ABS_VAR_FLOAT'):result[names.index(name)][1].pop()
    return result

def header(data):
    var=struct.unpack_from('<I',data,3)[0]
    obj=struct.unpack_from('<I',data,var+3)[0]
    size,largest,n=struct.unpack_from('<IIH',data,obj+8)
    offsets=list(struct.unpack_from('<'+'I'*n,data,obj+20))
    start=struct.unpack_from('<I',data,obj+3)[0]
    if not (7<=var<obj<start<=size<=len(data)) or offsets!=sorted(offsets) or offsets[0]!=size or offsets[-1]>=len(data):raise ValueError('Invalid SCM header')
    models=[data[p:p+24].split(b'\0')[0].decode('ascii') for p in range(var+12,obj,24)]
    return dict(start=start,main_size=size,offsets=offsets,models=models,largest=largest,global_limit=var)

def argument(data,pos):
    start=pos;t=data[pos];pos+=1
    types={1:('i',4),2:('H',2),3:('H',2),4:('b',1),5:('h',2),6:('h',2)}
    if t not in types:raise ValueError(f'Invalid SCM argument at {start}')
    fmt,size=types[t];v=struct.unpack_from('<'+fmt,data,pos)[0]
    return dict(at=start,type=t,value=v/16 if t==6 else v),pos+size

def decode(data,commands):
    h=header(data);result=[]
    ends=[h['main_size']]+h['offsets'][1:]+[len(data)]
    for index,(start,end) in enumerate(zip([h['start']]+h['offsets'],ends)):
        decoded=[];pos=start
        while pos<end:
            at=pos;op=struct.unpack_from('<H',data,pos)[0];pos+=2
            if op&0x7fff not in commands:raise ValueError(f'Unknown SCM command {op:04x} at {at}; previous {decoded[-3:]}')
            name,types=commands[op&0x7fff];args=[]
            for typ in types:
                if typ=='ARGTYPE_STRING':
                    args.append(dict(at=pos,type='text',value=data[pos:pos+8].split(b'\0')[0].decode('ascii')));pos+=8
                elif typ=='ARGUMENTS':
                    while data[pos]!=0:a,pos=argument(data,pos);args.append(a)
                    pos+=1
                else:a,pos=argument(data,pos);args.append(a)
            decoded.append(dict(at=at,end=pos,name=name,args=args))
        if pos!=end:raise ValueError('SCM instruction crosses section boundary')
        result.append(dict(index=index-1,start=start,end=end,commands=decoded))
    for section in result:
        starts={c['at'] for c in section['commands']}
        for c in section['commands']:
            if c['name'] not in ('GOTO','GOTO_IF_FALSE','GOSUB'):continue
            target=c['args'][0]['value'];target=target if target>=0 else section['start']-target
            if target not in starts:raise ValueError(f'SCM branch not at an instruction: {target}')
    return h,result

def fixed(data,arg,value):
    if arg['type']!=6:raise ValueError('Coordinate is not a fixed-point literal')
    integer=round(value*16)
    if not -32768<=integer<=32767:raise ValueError('Coordinate exceeds GTA III fixed-point range')
    struct.pack_into('<h',data,arg['at']+1,integer)
