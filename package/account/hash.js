// SPDX-License-Identifier: GPL-2.0-or-later
// osascript -l JavaScript hash.js SHORT_NAME [HASH_FILE] - with a file: store the salted hash of the owner's password in their
// record through OpenDirectory. macOS here sets passwords only with the security chip, which this tablet lacks.
ObjC.import('Foundation'); ObjC.import('OpenDirectory');
function run(argv) {
    const error = Ref(), attribute = 'dsAttrTypeNative:ShadowHashData';
    const node = $.ODNode.nodeWithSessionNameError($.ODSession.defaultSession, '/Local/Default', error);
    if (node.isNil()) return 'no node';
    const record = node.recordWithRecordTypeNameAttributesError('dsRecTypeStandard:Users', argv[0], $(), error);
    if (record.isNil()) return 'no record';
    const held = () => { const v = record.valuesForAttributeError(attribute, Ref()); return v.isNil() ? 0 : Number(v.count); };
    if (argv.length < 2) return 'record found, hashes ' + held();
    if (held()) return 'kept the hash it has';
    const data = $.NSData.dataWithContentsOfFile(argv[1]);
    if (data.isNil() || data.length < 100) return 'no hash file';
    if (!record.setValueForAttributeError($.NSArray.arrayWithObject(data), attribute, error))
        return 'refused: ' + (error[0] && !error[0].isNil() ? error[0].localizedDescription.js : 'no reason');
    record.synchronizeAndReturnError(Ref());
    return 'stored, hashes ' + held();
}
