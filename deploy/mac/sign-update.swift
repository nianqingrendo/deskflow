// SPDX-License-Identifier: MIT
import CryptoKit
import Foundation
import Security

private let keyQuery: [String: Any] = [
    kSecClass as String: kSecClassGenericPassword,
    kSecAttrService as String: "org.deskflow.deskflow.personal-release",
    kSecAttrAccount as String: "nianqingrendo/deskflow/mac-v1",
    kSecAttrSynchronizable as String: false
]

private enum ReleaseError: Error {
    case keychain(OSStatus)
    case missingKey, unavailableHardware, invalidPackage, invalidSignature
}

private typealias ReleaseKey = SecureEnclave.P256.Signing.PrivateKey

private func signingKey(canCreate: Bool) throws -> ReleaseKey {
    var query = keyQuery
    query[kSecReturnData as String] = true
    var result: CFTypeRef?
    let status = SecItemCopyMatching(query as CFDictionary, &result)
    if status == errSecSuccess, let wrappedKey = result as? Data {
        return try ReleaseKey(dataRepresentation: wrappedKey)
    }
    guard status == errSecItemNotFound else { throw ReleaseError.keychain(status) }
    guard canCreate else { throw ReleaseError.missingKey }
    guard SecureEnclave.isAvailable else { throw ReleaseError.unavailableHardware }
    let key = try ReleaseKey()
    var record = keyQuery
    record[kSecAttrLabel as String] = "Deskflow Mac release signing (Secure Enclave)"
    record[kSecAttrAccessible as String] = kSecAttrAccessibleWhenUnlockedThisDeviceOnly
    record[kSecValueData as String] = key.dataRepresentation
    let saved = SecItemAdd(record as CFDictionary, nil)
    guard saved == errSecSuccess else { throw ReleaseError.keychain(saved) }
    return key
}

private func signUpdate(_ path: String) throws {
    let file = URL(fileURLWithPath: path)
    guard file.lastPathComponent == "Deskflow-mac-arm64-update.zip" else { throw ReleaseError.invalidPackage }
    let archive = try Data(contentsOf: file, options: .mappedIfSafe)
    guard !archive.isEmpty, archive.count <= 256 * 1024 * 1024 else { throw ReleaseError.invalidPackage }
    let key = try signingKey(canCreate: false)
    let digest = SHA256.hash(data: archive)
    let signature = try key.signature(for: digest)
    guard key.publicKey.isValidSignature(signature, for: digest) else { throw ReleaseError.invalidSignature }
    print("<!-- deskflow-mac-signature-v1:\(signature.derRepresentation.base64EncodedString()) -->")
}

do {
    let arguments = Array(CommandLine.arguments.dropFirst())
    if arguments == ["init"] {
        print(try signingKey(canCreate: true).publicKey.pemRepresentation)
    } else if arguments.count == 2 && arguments.first == "sign" {
        try signUpdate(arguments[1])
    } else {
        fputs("Usage: swift sign-update.swift init | sign PATH/Deskflow-mac-arm64-update.zip\n", stderr)
        exit(2)
    }
} catch {
    fputs("Deskflow release signing failed: \(error)\n", stderr)
    exit(1)
}
