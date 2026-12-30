
### Responsible disclosure policy
At Cypherock, we believe that coordinated vulnerability disclosure is the right approach to better protect users. Please go through the [bug bounty](https://www.cypherock.com/bug-bounty) page on the Cypherock website to learn about the process to be followed when submitting a vulnerability report. Please report suspected vulnerabilities in private to bounty@cypherock.com.

### Reproducible builds
Read about our [reproducible firmware builds](VERIFY.md) to learn about how end-users can verify the OTA releases by building each release locally.

### Blind signing
Some signing requests contain data the device cannot decode and show in readable form, such as an EVM contract call with unknown call data or a raw data signing request. For these, the device shows a blind signing warning and the user must accept it before signing. A blind signature can authorize any action the signed data allows, including a transfer of funds.

Blind signing is by design: it lets the device work with dApps and integrations that need it, and whether to sign is the user's decision after the warning. Reports showing that blind signed data can be used as a transaction or to move funds are therefore not considered vulnerabilities. Only accept a blind signing request from an app you trust, for an action you started.
