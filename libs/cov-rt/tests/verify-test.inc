{
    .title = "tree absent, file absent"sv,
    .filename = "no_such"sv,
    .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
    .md5 = "f8944c1e3dbcfd520f09642e0c37d580"sv,
    .sha1 = "d1a0efedc00b67f30a14cdcb1d16a56e464e2154"sv,
    .expected =
        {
            .result = text::missing,
            .committed = 1659528019s,
            .message = "commit #1"sv,
        },
},
    {
        .title = "tree absent, file exact match"sv,
        .filename = "is/unix_added"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "192cc23d05c33a7b423da3e3e4653eff"sv,
        .sha1 = "d76762b8592ac4958463b65506cdef0779a2c8ef"sv,
        .expected =
            {
                .result = text::in_fs,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .lines = 7,
            },
    },
    {
        .title = "tree absent, file exact match"sv,
        .filename = "is/dos_added"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "bb676db434abbce3288d5340628bd527"sv,
        .sha1 = "32c8c8dfbaaae08061d84226fd15e201eef357fd"sv,
        .expected =
            {
                .result = text::in_fs,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .lines = 7,
            },
    },
    {
        .title = "tree absent, file mismatch"sv,
        .filename = "changed_added"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "bc6c4b9ea39a8c7a38adbb901a1371ec"sv,
        .sha1 = "41a032eda408297b081ba2232f94ab9225691324"sv,
        .expected =
            {
                .result = text::in_fs | text::mismatched,
                .committed = 1659528019s,
                .message = "commit #1"sv,
            },
    },
    {
        .title = "tree absent, file partial match"sv,
        .filename = "was/unix_added"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "2cf53ab4d7eea1982db88c25a3828e3c"sv,
        .sha1 = "8bf4a15d6a0f837f48715d915acff4ccb0dbab7d"sv,
        .expected =
            {
                .result = text::in_fs | text::different_newline,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .lines = 7,
            },
    },
    {
        .title = "tree absent, file partial match"sv,
        .filename = "was/dos_added"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "2b76ffb765d653a56beacd5f760d0ad8"sv,
        .sha1 = "8b129e114821849149ef0745c4c0c7c41caecaa0"sv,
        .expected =
            {
                .result = text::in_fs | text::different_newline,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .lines = 7,
            },
    },
    {
        .title = "tree exact match"sv,
        .filename = "is/unix"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "8f79a3b10223a4623fdb9fca4fc6ae05"sv,
        .sha1 = "d777ab63ae7dad06a984a0fac0ab21163787257d"sv,
        .expected =
            {
                .result = text::in_repo,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .oid = "71bbaa701d69ea7d9ec8f2f12aad9f287a9bc9cf"sv,
                .lines = 7,
            },
    },
    {
        .title = "tree exact match"sv,
        .filename = "is/dos"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "296ddaae4e81b800e77adba3c1316151"sv,
        .sha1 = "b6c5355d51a6dac72de203d48f9fc9751fa300e8"sv,
        .expected =
            {
                .result = text::in_repo,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .oid = "2f5d67ac22c3c29dfc00eb52103e42f3dbff82c4"sv,
                .lines = 7,
            },
    },
    {
        .title = "tree mismatch, file absent"sv,
        .filename = "no_more"sv,
        .commit = "a0972c81cbf6b70b4aa59b52ba4ccb8ff9a7890f"sv,
        .md5 = "34b73724d9dca34fdf1648db9716589c"sv,
        .sha1 = "6f87d7db1e4d667cae7ade9d17d7fa01f612c035"sv,
        .expected =
            {
                .result = text::missing,
                .committed = 1659528022s,
                .message = "commit #2"sv,
            },
    },
    {
        .title = "tree mismatch, file exact match"sv,
        .filename = "is/unix_changed"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "37ab8c7c4da9ca8fbec00eaf3de6b4e8"sv,
        .sha1 = "396961a7d1cb5c3a9e6e172c10cdc8dd9662e121"sv,
        .expected =
            {
                .result = text::in_fs,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .lines = 4,
            },
    },
    {
        .title = "tree mismatch, file exact match"sv,
        .filename = "is/dos_changed"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "b192515fac9067231f2f4a9b9359990d"sv,
        .sha1 = "73e5aae82f0cefbfccf70771567c8c5738b7eeef"sv,
        .expected =
            {
                .result = text::in_fs,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .lines = 4,
            },
    },
    {
        .title = "tree mismatch, file mismatch"sv,
        .filename = "changed"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "4c8fd7577b7010f18f5d66dd5740c453"sv,
        .sha1 = "a9198664eaf0a42091e25495bc4de46ba7c6a4d3"sv,
        .expected =
            {
                .result = text::in_repo | text::in_fs | text::mismatched,
                .committed = 1659528019s,
                .message = "commit #1"sv,
            },
    },
    {
        .title = "tree mismatch, file partial match"sv,
        .filename = "was/unix_changed"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "aa38c98956b8ddffe81e23f1fe9253fe"sv,
        .sha1 = "86921041beaaf22acd9c95758e32a375deae1af8"sv,
        .expected =
            {
                .result = text::in_fs | text::different_newline,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .lines = 4,
            },
    },
    {
        .title = "tree mismatch, file partial match"sv,
        .filename = "was/dos_changed"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "67383d5c08f089e49705f2986e2e20a9"sv,
        .sha1 = "448c5e3b9821905322b6241ad4fa6b3a789805ca"sv,
        .expected =
            {
                .result = text::in_fs | text::different_newline,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .lines = 4,
            },
    },
    {
        .title = "tree partial match"sv,
        .filename = "was/unix"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "52207cf45fe6cfa78f0c55dbf7c6a636"sv,
        .sha1 = "c8ad7e2ec3ceeea77e8ecc867994764ca32fc683"sv,
        .expected =
            {
                .result = text::in_repo | text::different_newline,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .oid = "7cc167da4bde93cc6833574e4dd19ab26bbdf6e6"sv,
                .lines = 7,
            },
    },
    {
        .title = "tree partial match"sv,
        .filename = "was/dos"sv,
        .commit = "34c845392a2c508e1a6d7755740485f24f4e19c9"sv,
        .md5 = "12064ef3c30e5aff493203d851aa869b"sv,
        .sha1 = "f7917f0063615e01eae2a38b601c5b900f9f3702"sv,
        .expected =
            {
                .result = text::in_repo | text::different_newline,
                .committed = 1659528019s,
                .message = "commit #1"sv,
                .oid = "d0127abdaa8e249417ef3c0098659bc266455508"sv,
                .lines = 7,
            },
    },
