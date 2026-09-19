# 20260918 ZJH 缺省方案的「种子」脚本（cmake -P 脚本模式跑，不是 include 进工程的模块）。
# 起因：exe 旁的 recipes/ 同时担着两个角色——① 仓库带来的缺省方案（种子），② 用户在界面里配好的
# 现场方案（存档，界面保存就写在这里，assets/ 下还有模型与参考图）。原先 POST_BUILD 是
# `copy_directory 仓库/recipes → exe旁/recipes`，每次构建都用仓库版**无声盖回**现场版；用户 09-17
# 在界面里配好的 AA 区方案就是这么在我的一次重新编译里丢的（模型资产在 assets/ 下侥幸没被碰）。
# 现在改成「只补缺失」：目标已存在就原样保留并在构建输出里点名，缺的才补。
# 入参（-D 传）：
#   SRC_DIR    仓库里的 recipes 目录
#   DST_DIR    exe 旁的 recipes 目录
#   FORCE_SEED ON 时恢复老行为（仓库版强制覆盖现场版），由 -DQUARTZ_FORCE_SEED_RECIPES=ON 打开
if(NOT DEFINED SRC_DIR OR NOT DEFINED DST_DIR)
    message(FATAL_ERROR "QuartzSeedRecipes.cmake: -DSRC_DIR= and -DDST_DIR= are required")
endif()
# 20260918 ZJH 仓库里没有 recipes/ 就什么都不做——裁剪过的检出也能构建，不因缺目录而失败
if(NOT EXISTS "${SRC_DIR}")
    return()
endif()
file(MAKE_DIRECTORY "${DST_DIR}")
# 20260918 ZJH 取相对路径列表：recipes/ 目前是平铺的 *.json，但用递归 + 相对路径，
# 将来分子目录（例如按机型分）也不用再改这里
file(GLOB_RECURSE g_relFiles RELATIVE "${SRC_DIR}" "${SRC_DIR}/*")
set(g_seeded "")   # 本次补进去的（目标原先没有）
set(g_kept "")     # 本次跳过的（目标已存在，保留现场版）
foreach(rel IN LISTS g_relFiles)
    set(dstFile "${DST_DIR}/${rel}")
    # 20260918 ZJH 已存在且没开强制：保留现场版。这一条就是本脚本存在的全部理由
    if(EXISTS "${dstFile}" AND NOT FORCE_SEED)
        list(APPEND g_kept "${rel}")
    else()
        # 20260918 ZJH file(COPY) 的 DESTINATION 收的是目录，所以先取出目标文件所在目录并建好
        get_filename_component(dstDir "${dstFile}" DIRECTORY)
        file(MAKE_DIRECTORY "${dstDir}")
        # 20260918 ZJH 强制覆盖这一路必须先删：file(COPY) 会「目标已存在且时间戳相同就跳过」，
        # 实测 -DQUARTZ_FORCE_SEED_RECIPES=ON 时它一声不吭地什么都没拷（日志却说补入了）。
        # 目标不存在时这句是空操作，不影响正常的补缺一路
        file(REMOVE "${dstFile}")
        file(COPY "${SRC_DIR}/${rel}" DESTINATION "${dstDir}")
        list(APPEND g_seeded "${rel}")
    endif()
endforeach()
# 20260918 ZJH 两条 STATUS 的文案一律用英文：它们经 MSBuild 控制台输出，而中文 Windows 的
# 控制台按 GBK 解码这串 UTF-8 字节，中文实测必乱码（"淇濈暀鐜板満鐗?..."），提示也就白提了。
# 两条都要打：补了什么、以及**哪些没被覆盖**。后者是关键——
# 仓库里改了缺省方案却不见效时，构建输出里这一行就是答案，不用再去猜
if(g_seeded)
    string(REPLACE ";" " " msgSeeded "${g_seeded}")
    message(STATUS "recipes: seeded ${msgSeeded}")
endif()
if(g_kept)
    string(REPLACE ";" " " msgKept "${g_kept}")
    message(STATUS "recipes: kept local ${msgKept}"
                   " (delete the file and rebuild, or configure with -DQUARTZ_FORCE_SEED_RECIPES=ON,"
                   " to take the repository version instead)")
endif()
