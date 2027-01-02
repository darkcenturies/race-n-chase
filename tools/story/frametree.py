"""Bind the common transform traversal to each matching librw layout."""


def adapt(text):
    start = text.index("/* Synch just LTM matrices in a hierarchy */")
    end = text.index("/* Sync the LTMs of the hierarchy", start)
    old = text[start:end]
    if (old.count("Matrix::mult(&frame->ltm, &frame->matrix,") != 2 or
            old.count("ObjectWithFrame::fromFrame(lnk)->sync();") != 2 or
            old.count("hierarchyFlags |= frame->object.privateFlags;") != 2):
        raise ValueError("Check hierarchy traversal, flags and object callbacks")
    text = '#include "FrameTree.h"\n' + text[:start] + """
template<bool matrices, bool objects>
struct RncFrameVisit {
    bool changed(Frame* node) const {
        return matrices && (node->object.privateFlags & Frame::SUBTREESYNCLTM);
    }
    void apply(Frame* node, bool update) const {
        if (matrices && update)
            Matrix::mult(&node->ltm, &node->matrix, &node->getParent()->ltm);
        if (objects) {
            FORLIST(lnk, node->objectList)
                ObjectWithFrame::fromFrame(lnk)->sync();
            node->object.privateFlags &= ~Frame::SUBTREESYNCOBJ;
        }
        if (matrices)
            node->object.privateFlags &= ~Frame::SUBTREESYNCLTM;
    }
};

""" + text[end:]
    for kind, root, mode in (("LTM", "this", "true,false"), ("", "frame", "true,true"),
                             ("Obj", "frame", "false,true")):
        flags = root + "->object.privateFlags"
        old = f"sync{kind}Recurse({root}->child" + ("" if kind == "Obj" else ", " + flags) + ");"
        if text.count(old) != 1:
            raise ValueError("Unexpected frame traversal call " + old)
        dirty = "false" if kind == "Obj" else f"({flags} & Frame::SUBTREESYNCLTM)!=0"
        text = text.replace(old, f"rnc_tree::children({root},{dirty},RncFrameVisit<{mode}>());")
    return text
