"""Route both native graphics ABIs to one Vulkan command implementation."""
import subprocess

COMMANDS = """
BeginCommandBuffer EndCommandBuffer CmdExecuteCommands CmdBindPipeline
CmdBindVertexBuffers CmdBindIndexBuffer CmdSetCullMode CmdSetDepthTestEnable
CmdSetDepthWriteEnable CmdSetDepthCompareOp CmdSetFrontFace CmdSetViewport
CmdSetScissor CreateGraphicsPipelines CmdSetDepthBias CmdSetDepthBiasEnable
CmdSetStencilTestEnable CmdSetStencilOp CmdSetStencilCompareMask CmdSetStencilWriteMask
CmdSetStencilReference CmdDraw CmdDrawIndexed CmdDrawIndexedIndirect QueueSubmit QueuePresentKHR
""".split()
renames = {b"vk"+s.encode(): b"RncGpu"+s.encode() for s in COMMANDS}
required = {b"RncGpu"+s.encode() for s in
            """BeginCommandBuffer EndCommandBuffer CreateGraphicsPipelines CmdBindPipeline
            CmdBindVertexBuffers CmdSetStencilReference CmdDrawIndexed QueueSubmit QueuePresentKHR""".split()}


def validate(refs, owner):
    missing = required - refs
    if missing or refs.intersection(renames):
        raise ValueError(f"{owner} has incomplete Vulkan routing, missing {missing}")


def archive(llvm, src, dest):
    rules = dest.with_suffix(".rules")
    rules.write_bytes(b"".join(a+b" "+b+b"\n" for a, b in renames.items()))
    subprocess.run([llvm/"bin/llvm-objcopy.exe", "--redefine-syms="+str(rules), src, dest], check=True)
    symbols = subprocess.check_output([llvm/"bin/llvm-nm.exe", "-u", dest])
    validate(set(symbols.split()), dest)
    return dest
