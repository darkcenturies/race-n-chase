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
direct = {b"vk"+s.encode(): b"RncGpu"+s.encode() for s in
          """CreateDevice DestroyDevice DestroyRenderPass CmdBeginRenderPass
          CmdEndRenderPass CmdClearAttachments""".split()}
required = {b"RncGpu"+s.encode() for s in
            """BeginCommandBuffer EndCommandBuffer CreateGraphicsPipelines CmdBindPipeline
            CmdBindVertexBuffers CmdSetStencilReference CmdDrawIndexed QueueSubmit QueuePresentKHR""".split()}


def validate(refs, owner):
    missing = required - refs
    if missing or refs.intersection(renames):
        raise ValueError(f"{owner} has incomplete Vulkan routing, missing {missing}")


def archive(llvm, src, dest):
    rules = dest.with_suffix(".rules")
    rules.write_bytes(b"".join(a+b" "+b+b"\n" for a, b in {**renames, **direct}.items()))
    subprocess.run([llvm/"bin/llvm-objcopy.exe", "--redefine-syms="+str(rules), src, dest], check=True)
    symbols = subprocess.check_output([llvm/"bin/llvm-nm.exe", "-u", dest])
    refs = set(symbols.split())
    validate(refs, dest)
    hooks = {b"RncGpuBatchMesh", b"RncGpuBeforeDirect", b"RncGpuForgetMesh",
             b"RncGpuLastIndirect", b"RncGpuRegisterProgram", b"RncGpuProgramId"}
    missing = (set(direct.values()) | hooks) - refs
    if missing or refs.intersection(direct):
        raise ValueError(f"{dest} missing direct batch routes {missing}")
    return dest
